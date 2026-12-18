"""Independent-process six-seat sync/fault measurement on loopback.

Each guest connects through a loopback relay so burst latency, partial packet
delivery, disconnect and terminal confirmation faults are applied to real TCP
streams. No gameplay state is injected; all processes run production Room.
"""
import asyncio as aio
import os
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from faultrelay import Bridge, free_port

HERE = Path(__file__).resolve().parent
os.chdir(HERE)
os.environ['STAGE'] = str((HERE / '../private/assets').resolve())
EXE = os.environ.get('SYNC_EXE', './private/sync')
LAST_STAGES = []
LAST_OUTPUTS = []


def keys_index(frame):
    return frame.index


async def run_trial(name, target=241, delay_ms=0, fault=None, stall_ms=0, stall_seat=4, stall_at=70,
                    timeout=45, env_extra=None, quiet=False):
    host_port = await free_port()
    relay = Bridge(host_port, fault) if fault else None
    public_port = await relay.start() if relay else host_port
    procs = []

    async def launch(seat, port):
        env = dict(os.environ); env.update(env_extra or {})
        p = await aio.create_subprocess_exec(
            EXE, str(seat), str(port), str(target), str(stall_ms), str(stall_seat), str(stall_at),
            stdout=aio.subprocess.PIPE, stderr=aio.subprocess.PIPE, env=env)
        procs.append(p)
        if seat == 0:
            data = await aio.wait_for(p.stdout.readline(), 8)
            assert data.strip().startswith(b'joined 1'), data
        else:
            # Wait for host to report the increment so accept order is seat order.
            host = procs[0].stdout
            for _ in range(50):
                line = await aio.wait_for(host.readline(), 8)
                assert line.strip() == f'joined {seat+1}'.encode(), (name, seat, line)
                break
        return p

    try:
        for seat in range(6):
            await launch(seat, host_port if seat == 0 else public_port)
        rows = await aio.wait_for(
            aio.gather(*(p.communicate() for p in procs[1:])), timeout)
        out = [await aio.wait_for(procs[0].communicate(), 5)]
        # host stdout was partially consumed during join; only final line remains
        outputs = [out[0][0].decode()] + [r[0].decode() for r in rows]
        errs = [out[0][1].decode()] + [r[1].decode() for r in rows]
        # host first lines were consumed; recover its result from collected lines
        # by reading the accumulated buffer if needed (communicate returns rest).
        results = []
        stages = []
        for i, text in enumerate(outputs):
            lines = [x for x in text.splitlines() if x.startswith(('result ', 'aborted '))]
            results.append(lines[-1] if lines else '')
            sl = [x for x in text.splitlines() if x.startswith('stages ')]
            stages.append(sl[-1] if sl else '')
        global LAST_STAGES, LAST_OUTPUTS
        LAST_STAGES = stages
        LAST_OUTPUTS = outputs
        if not quiet:
            print(f'== {name} target={target} delay_ms={delay_ms} stall={stall_ms}ms seat={stall_seat}')
            for i, r in enumerate(results):
                print(f'  p{i}: {r or "(no result)"}' + (f' err={errs[i].strip()}' if errs[i].strip() else ''))
                if stages[i]:
                    print(f'       {stages[i]}')
        return results, errs, [p.returncode for p in procs]
    finally:
        for p in procs:
            if p.returncode is None:
                p.kill()
        await aio.gather(*(p.wait() for p in procs), return_exceptions=True)
        if relay:
            await relay.stop()


def parse(row):
    return dict(x.split('=', 1) for x in row.split()[1:] if '=' in x)


def all_ok(rows, target, swings='2,2,2,2,2,2'):
    hits = [parse(r) for r in rows]
    assert all(h.get('ticks') == str(target) for h in hits), hits
    digests = {h['digest'] for h in hits}
    assert len(digests) == 1, digests
    assert all(h['swings'] == swings for h in hits), hits
    return hits[0]


async def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'quick'
    target = int(os.environ.get('SYNC_TARGET', '241'))

    # 1. Clean six-seat baseline with press, release, press again per seat.
    rows, _, _ = await run_trial('clean', target=target)
    base = all_ok(rows, target)
    print('clean digest', base['digest'], 'swings', base['swings'])

    # 2. One-seat 360 ms suspension: other seats keep sampling while blocked.
    rows, _, _ = await run_trial('stall', target=max(target, 180), stall_ms=360, stall_seat=4)
    stalled = all_ok(rows, max(target, 180))
    assert stalled['digest'] == base['digest']
    print('stall digest', stalled['digest'], 'max_debt', stalled['max_seen_debt'])

    # 3. Burst delay: host->guest broadcast paused 180 ms at Keys index 80.
    state = {'done': set()}

    def burst(direction, seat, frame):
        if direction[0] == 's2c' and keys_index(frame) == 80 and seat not in state['done']:
            state['done'].add(seat)
            return {'delay_ms': 180}
        return None

    rows, _, _ = await run_trial('burst', target=target, fault=burst)
    all_ok(rows, target)
    print('burst PASS')

    # 4. Partial packet / half-packet: split header and body across writes.
    def partial(direction, seat, frame):
        if keys_index(frame) in (60, 61) and direction[0] in ('c2s', 's2c'):
            raw = frame.raw
            return {'chunks': [(raw[:5], 35), (raw[5:9], 25), (raw[9:], 0)]}
        return None

    rows, _, _ = await run_trial('partial', target=target, fault=partial)
    all_ok(rows, target)
    print('partial PASS')

    # 5. Disconnect during play: close seat 3 connection at Keys index 100.
    def drop(direction, seat, frame):
        if seat == 3 and keys_index(frame) == 100 and direction[0] == 'c2s':
            return {'close_now': True}
        return None

    def drop_backlog(direction, seat, frame):
        if seat == 3 and keys_index(frame) == 100 and direction[0] == 'c2s':
            return {'close_now': True}
        if direction[0] == 's2c' and keys_index(frame) < 100:
            return {'delay_ms': 15}
        return None

    async def check_disconnect(label, env_extra=None, fault_fn=drop):
        rows, errs, codes = await run_trial(label, target=target, fault=fault_fn,
                                            env_extra=env_extra)
        assert all(r.startswith('aborted ') for r in rows), rows
        parsed_abort = [dict(x.split('=', 1) for x in r.split()[1:] if '=' in x) for r in rows]
        assert all(p.get('reason') for p in parsed_abort), parsed_abort
        assert len({p.get('tick') for p in parsed_abort}) == 1, parsed_abort
        print(label, 'codes', codes, 'all aborted at tick', parsed_abort[0]['tick'],
              'reason', parsed_abort[0]['reason'])

    await check_disconnect('disconnect')
    await check_disconnect('disconnect_skew', {'SYNC_HZ': '30,90,90,30,90,90'})
    await check_disconnect('disconnect_skew2', {'SYNC_HZ': '60,60,60,30,60,60'})
    await check_disconnect('disconnect_backlog', {'SYNC_HZ': '30,90,90,30,90,90'}, drop_backlog)

    if mode != 'quick':
        # Low-throughput broadcast (30 ticks/s) crosses the 360-sample Pace
        # capacity. Late press/release/press at sample 800..855 must survive.
        def slow_broadcast(direction, seat, frame):
            if direction[0] == 's2c':
                return {'delay_ms': 100}
            return None
        rows, errs, codes = await run_trial('slow', target=900, fault=slow_broadcast,
                                             env_extra={'SYNC_LATE': '1'}, timeout=50)
        hits = [parse(r) for r in rows if r.startswith('result ')]
        print('slow parsed', len(hits), 'codes', codes)
        assert len(hits) == 6, (len(hits), errs)
        assert all(h['ticks'] == '900' for h in hits), hits
        assert len({h['digest'] for h in hits}) == 1, hits
        assert all(h['swings'] == '4,4,4,4,4,4' for h in hits), [h['swings'] for h in hits]
        print('slow PASS digests', sorted({h['digest'] for h in hits}),
              'swings', sorted({h['swings'] for h in hits}),
              'max_seen_debt', sorted({h['max_seen_debt'] for h in hits}))


if __name__ == '__main__':
    aio.run(main())
