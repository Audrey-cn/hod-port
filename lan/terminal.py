"""Six-seat chapter-4 terminal confirmation interruption on independent Mac clients.

Uses the production desktop client and real chapter route inputs. Optional
loopback relay injects faults at Victory/Receipt frames. No state injection.
"""
import asyncio as aio
import os
import re
import sys
import time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from faultrelay import Bridge, free_port

HERE = Path(__file__).resolve().parent
os.chdir(HERE)
ENV = dict(os.environ)
ENV['STAGE'] = str((HERE / '../private/assets').resolve())
EXE = './private/lan-mac'
CODE = '082714'


def parse_result(text):
    state = None
    for m in re.finditer(r'^state=(\w+)', text, re.M):
        state = m.group(1)
    tick = None
    for m in re.finditer(r'^tick=(\d+) digest=([0-9a-f]+)', text, re.M):
        tick = (int(m.group(1)), m.group(2))
    return {'state': state, 'tick': tick}


async def run(mode='clean', timeout=100):
    internal = await free_port()
    fault_log = []

    def fault(direction, seat, frame):
        if mode == 'clean':
            return None
        if mode == 'receipt_loss_s2c':
            # Host broadcasts Receipt to seat 5; relay drops it and aborts.
            if direction[0] == 's2c' and frame.kind == 8 and seat == 5:
                fault_log.append(('drop', direction, seat, frame.kind, frame.index))
                return {'drop': True, 'close_now': True}
        if mode == 'receipt_loss_c2s':
            # Guest 5 Receipt reaches host, then relay aborts both directions.
            if direction[0] == 'c2s' and frame.kind == 8 and seat == 5:
                fault_log.append(('forward_close', direction, seat, frame.kind, frame.index))
                return {'close_after': True}
        if mode == 'receipt_drop_c2s':
            # Guest 5 Receipt never reaches host; no barrier consensus.
            if direction[0] == 'c2s' and frame.kind == 8 and seat == 5:
                fault_log.append(('drop', direction, seat, frame.kind, frame.index))
                return {'drop': True, 'close_now': True}
        if mode == 'victory_loss_c2s':
            if frame.kind == 6 and direction[0] == 'c2s' and seat == 5:
                fault_log.append(('drop', direction, seat, frame.kind, frame.index))
                return {'close_now': True}
        if mode == 'commit_loss_s2c':
            # Host's final Commit broadcast is dropped for seat 5 and aborted.
            if direction[0] == 's2c' and frame.kind == 10 and seat == 5:
                fault_log.append(('drop', direction, seat, frame.kind, frame.index))
                return {'drop': True, 'close_now': True}
        if mode == 'commit_loss_c2s':
            # Guest 5 Commit reaches host then the connection aborts.
            if direction[0] == 'c2s' and frame.kind == 10 and seat == 5:
                fault_log.append(('forward_close', direction, seat, frame.kind, frame.index))
                return {'close_after': True}
        if mode == 'duplicate_commit_retry':
            # Retry/duplicate terminal Commit from seat 5 to host.
            if direction[0] == 'c2s' and frame.kind == 10 and seat == 5:
                fault_log.append(('duplicate', direction, seat, frame.kind, frame.index))
                return {'chunks': [(frame.raw, 0), (frame.raw, 0)]}
        if mode == 'duplicate_receipt_retry':
            # Retry/duplicate Receipt from seat 5 crosses into next barrier.
            if direction[0] == 'c2s' and frame.kind == 8 and seat == 5:
                fault_log.append(('duplicate', direction, seat, frame.kind, frame.index))
                return {'chunks': [(frame.raw, 0), (frame.raw, 0)]}
        return None

    relay = None if mode == 'clean' else Bridge(internal, fault)
    public = await relay.start() if relay else internal
    logdir = HERE / 'private' / f'terminal-{mode}-{int(time.time())}'
    logdir.mkdir(parents=True, exist_ok=True)
    procs = []

    async def launch(role_args, env_port, name, wait_for=None, deadline=15):
        env = dict(ENV)
        env['LAN_PORT'] = str(env_port)
        env['LAN_LEDGER'] = str(logdir / f'{name}.ledger')
        path = logdir / f'{name}.log'
        out = path.open('w')
        p = await aio.create_subprocess_exec(
            EXE, *role_args, stdout=out, stderr=aio.subprocess.STDOUT, env=env)
        procs.append((name, p, out))
        end = time.monotonic() + deadline
        while wait_for and time.monotonic() < end:
            text = path.read_text() if path.exists() else ''
            if wait_for in text:
                return p, path
            if p.returncode is not None:
                raise RuntimeError(f'{name} exited early\n{text}')
            await aio.sleep(0.05)
        if wait_for:
            raise RuntimeError(f'{name} wait timeout for {wait_for}\n{path.read_text()}')
        return p, path

    try:
        # Host stays at spawn with neutral input, matching the wireless room.
        _, host_path = await launch(
            ['host', '127.0.0.1', CODE, '4', '--players', '6'], internal, 'host',
            wait_for='limit=')
        await aio.sleep(0.3)
        guests = []
        for i in range(1, 6):
            args = ['join', '127.0.0.1', CODE, '4']
            if i == 1:
                args += ['--route', 'tapes/s3.guest.rle']
            if i in (4, 5):
                args += ['--input', 'tapes/s3.pair.rle']
            _, path = await launch(args, public, f'guest-{i}',
                                   wait_for=f'lobby={i+1}/6 local_slot={i}')
            guests.append(path)
        end = time.monotonic() + timeout
        while any(p.returncode is None for _, p, _ in procs):
            if time.monotonic() > end:
                raise RuntimeError('terminal trial timeout')
            if any(p.returncode not in (None, 0) for _, p, _ in procs):
                break
            await aio.sleep(0.2)
        # Allow peers to observe closure/failure.
        await aio.sleep(0.5)
        for _, p, _ in procs:
            if p.returncode is None:
                p.terminate()
        await aio.gather(*(p.wait() for _, p, _ in procs), return_exceptions=True)
        for _, _, out in procs:
            out.close()
        text_host = host_path.read_text()
        rows = {'host': parse_result(text_host), 'guests': []}
        cleared = 0
        digests = set()
        for path in guests:
            r = parse_result(path.read_text())
            rows['guests'].append(r)
            if r['state'] == 'cleared':
                cleared += 1
            if r['tick']:
                digests.add(r['tick'][1])
        if rows['host']['state'] == 'cleared':
            cleared += 1
        if rows['host']['tick']:
            digests.add(rows['host']['tick'][1])
        print(f'== terminal mode={mode} fault_events={fault_log} logdir={logdir}')
        print(f'host state={rows["host"]["state"]} tick={rows["host"]["tick"]}')
        for i, r in enumerate(rows['guests'], 1):
            print(f'guest{i} state={r["state"]} tick={r["tick"]}')
        print(f'cleared_processes={cleared}/6 digests={sorted(digests)}')
        ledgers=[logdir/f'{name}.ledger' for name in ['host','guest-1','guest-2','guest-3','guest-4','guest-5']]
        existing=[str(p) for p in ledgers if p.exists()]
        if existing:
            import subprocess as sp
            out=sp.run(['./private/settle_recover',*existing],capture_output=True,text=True)
            for line in out.stdout.splitlines(): print('ledger_recover '+line)
            print('ledger_recover_exit',out.returncode)
        return cleared, len(digests), rows
    finally:
        for _, p, out in procs:
            if p.returncode is None:
                p.kill()
            try:
                out.close()
            except Exception:
                pass
        await aio.gather(*(p.wait() for _, p, _ in procs), return_exceptions=True)
        if relay:
            await relay.stop()


if __name__ == '__main__':
    mode = sys.argv[1] if len(sys.argv) > 1 else 'clean'
    aio.run(run(mode))
