"""R4 six-seat terminal reconnect: real network recovery, per-seat private
storage, crash/restart, duplicate reconnect, wrong-session rejection and
inventory/clear-flag verification.

Each client process receives only its own directory (LAN_LEDGER and LAN_STORE);
no client reads another seat's files. Verification/printing is done by the
harness after processes exit. Usage:
  python3 -B recover.py [commit_crash_s2c|commit_loss_s2c]
"""
import asyncio as aio
import os
import shutil
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import terminal
from faultrelay import free_port

HERE = Path(__file__).resolve().parent
os.chdir(HERE)
EXE = './private/lan-mac'
SEAT_NAMES = ['host', 'guest-1', 'guest-2', 'guest-3', 'guest-4', 'guest-5']
CODE = terminal.CODE


def read_ledger(path):
    rec = {}
    p = Path(path)
    if not p.exists():
        return rec
    for line in p.read_text().splitlines():
        if '=' in line:
            k, v = line.split('=', 1)
            rec[k] = v
    return rec


def read_store(seatdir):
    pouch = Path(seatdir) / 'store' / 'pouch'
    clear = Path(seatdir) / 'store' / 'clear'
    out = {'pouch': pouch.read_text().strip() if pouch.exists() else '',
           'clear': clear.read_text().strip() if clear.exists() else ''}
    text = out['pouch']
    total = 0
    counts = {}
    if text.startswith('P21/'):
        body = text[4:]
        if body:
            for item in body.split(','):
                k, n = item.split('=')
                counts[int(k)] = int(n)
                total += int(n)
    out['total'] = total
    out['counts'] = counts
    return out


def seat_state(seatdir, award, session, digest, stage, ticks):
    led = read_ledger(Path(seatdir) / 'settlement.ledger')
    st = read_store(seatdir)
    clear = st['clear']
    clear_ok = (f'session={session}' in clear and f'digest={digest}' in clear
                and f'stage={stage}' in clear and f'ticks={ticks}' in clear)
    return {
        'ledger': led.get('state', 'none'),
        'applied': led.get('state') == 'applied',
        'clear': clear_ok,
        'total': st['total'],
        'award_count': st['counts'].get(award, 0),
        'pouch': st['pouch'],
        'earned': led.get('earned', ''),
        'session': led.get('session'),
        'digest': led.get('digest'),
        'awards': led.get('awards', ''),
        'seat': led.get('seat'),
    }


def summary_line(label, name, info):
    return (f'{label} seat={name} seat_field={info["seat"]} ledger={info["ledger"]} '
            f'applied={int(info["applied"])} clear={int(info["clear"])} '
            f'pouch_total={info["total"]} award_count={info["award_count"]} '
            f'pouch={info["pouch"] or "P21/"} earned={info["earned"] or "-"} '
            f'session={info["session"]} digest={info["digest"]}')


async def launch_recover(args, port, seatdir, logpath, extra=None, wait_for=None, timeout=25):
    env = dict(terminal.ENV)
    env['LAN_PORT'] = str(port)
    env['LAN_LEDGER'] = str(Path(seatdir) / 'settlement.ledger')
    env['LAN_STORE'] = str(Path(seatdir) / 'store')
    env['LAN_STORE_LABEL'] = extra.get('label', 'recovery') if extra else 'recovery'
    if extra:
        for k, v in extra.items():
            if k != 'label':
                env[k] = str(v)
    out = Path(logpath).open('w')
    p = await aio.create_subprocess_exec(EXE, *args, stdout=out, stderr=aio.subprocess.STDOUT, env=env)
    end = time.monotonic() + (15 if wait_for else 3)
    if wait_for:
        while time.monotonic() < end:
            text = Path(logpath).read_text(errors='replace') if Path(logpath).exists() else ''
            if wait_for in text:
                return p, out
            if p.returncode is not None:
                raise RuntimeError(f'{logpath} exited early\n{text}')
            await aio.sleep(0.05)
        _err=Path(logpath).read_text(errors='replace')
        raise RuntimeError(f'{logpath} wait timeout {wait_for}\n{_err}')
    try:
        await aio.wait_for(p.wait(), timeout)
    except aio.TimeoutError:
        p.kill()
        await p.wait()
        _err=Path(logpath).read_text(errors='replace')
        raise RuntimeError(f'{logpath} timeout\n{_err}')
    out.close()
    return p, out


async def recovery_round(logdir, port, duplicate=False, window=8000, hold=4000):
    logs = Path(logdir)
    host_log = logs / 'recovery-host.log'
    hp, ho = await launch_recover(
        ['host', '127.0.0.1', CODE, '4', '--players', '6', '--recover'],
        port, logs / 'host', host_log,
        {'label': 'recovery', 'LAN_RECOVER_WINDOW_MS': window, 'LAN_RECOVER_HOLD_MS': hold},
        wait_for='state=recovering')
    for i in range(1, 6):
        name = f'guest-{i}'
        glog = logs / f'recovery-{name}.log'
        p, o = await launch_recover(
            ['join', '127.0.0.1', CODE, '4', '--recover'],
            port, logs / name, glog, {'label': 'recovery'})
        o.close()
        if p.returncode != 0:
            print(f'RECOVERY_GUEST_FAIL {name} rc={p.returncode}\n{glog.read_text()}')
            raise RuntimeError('recovery guest failed')
    dup_text = None
    if duplicate:
        dlog = logs / 'recovery-duplicate-guest-5.log'
        p, o = await launch_recover(
            ['join', '127.0.0.1', CODE, '4', '--recover'],
            port, logs / 'guest-5', dlog, {'label': 'recovery_duplicate'})
        o.close()
        dup_text = dlog.read_text()
        if p.returncode != 0:
            print(f'RECOVERY_DUPLICATE_FAIL rc={p.returncode}\n{dup_text}')
            raise RuntimeError('duplicate reconnect failed')
        print('RECOVERY_DUPLICATE', [ln for ln in dup_text.splitlines()
                                     if ln.startswith(('state=cleared', 'store '))][-2:])
    try:
        await aio.wait_for(hp.wait(), 20)
    except aio.TimeoutError:
        hp.kill()
        await hp.wait()
        raise
    ho.close()
    return host_log.read_text(), dup_text


async def wrong_session_round(logdir, port):
    logs = Path(logdir)
    window = 5000
    hp, ho = await launch_recover(
        ['host', '127.0.0.1', CODE, '4', '--players', '6', '--recover'],
        port, logs / 'host', logs / 'wrong-host.log',
        {'label': 'wrong_host', 'LAN_RECOVER_WINDOW_MS': window, 'LAN_RECOVER_HOLD_MS': 500},
        wait_for='state=recovering')
    src_seat = logs / 'guest-5'
    wrong_results = []
    wrong_dirs = []
    for tag, mutate in [('session', 'session'), ('digest', 'digest')]:
        wdir = logs / f'wrong-{tag}'
        if wdir.exists():
            shutil.rmtree(wdir)
        wdir.mkdir(parents=True)
        shutil.copytree(src_seat / 'store', wdir / 'store')
        text = (src_seat / 'settlement.ledger').read_text()
        lines = []
        for ln in text.splitlines():
            if ln.startswith('session=') and mutate == 'session':
                n = int(ln.split('=', 1)[1]) + 1
                ln = f'session={n}'
            elif ln.startswith('digest=') and mutate == 'digest':
                n = int(ln.split('=', 1)[1]) ^ 1
                ln = f'digest={n}'
            lines.append(ln)
        (wdir / 'settlement.ledger').write_text('\n'.join(lines) + '\n')
        before_store = read_store(wdir)
        logpath = logs / f'wrong-{tag}.log'
        p, o = await launch_recover(
            ['join', '127.0.0.1', CODE, '4', '--recover'], port, wdir, logpath,
            {'label': 'wrong_' + tag})
        o.close()
        text = logpath.read_text()
        after_store = read_store(wdir)
        row = [ln for ln in text.splitlines() if ln.startswith('state=')][-1]
        print(f'WRONG_{tag.upper()} rc={p.returncode} {row} store_unchanged={int(before_store == after_store)}')
        wrong_results.append((p.returncode, row, before_store == after_store))
        wrong_dirs.append(wdir)
    await aio.wait_for(hp.wait(), 12)
    ho.close()
    host_text = (logs / 'wrong-host.log').read_text()
    host_lines = [ln for ln in host_text.splitlines() if ln.startswith('state=')]
    print('WRONG_HOST', host_lines[-1] if host_lines else 'no-state')
    return wrong_results, host_lines, host_text


async def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'commit_crash_s2c'
    result = {}
    cleared, ndigest, rows = await terminal.run(mode, timeout=100, result_out=result, offline_recover=False)
    logdir = Path(result['logdir'])
    print(f'R4_PARTITION mode={mode} logdir={logdir} cleared_processes={cleared}/6 digests={ndigest}')
    # Partition-time authoritative private stores (harness reads per-seat dirs).
    seats = result['seats']
    led0 = read_ledger(Path(seats['host']) / 'settlement.ledger')
    session = led0.get('session')
    digest = led0.get('digest')
    awards = [int(x) for x in led0.get('awards', '').split(',')]
    stage = int(led0.get('stage', '0'))
    ticks = int(led0.get('ticks', '0'))
    part = {}
    for i, name in enumerate(SEAT_NAMES):
        info = seat_state(seats[name], awards[i], session, digest, stage, ticks)
        part[name] = info
        print(summary_line('PARTITION', name, info))
    assert part['guest-5']['ledger'] == 'prepared' and not part['guest-5']['applied']
    assert not part['guest-5']['clear'] and part['guest-5']['total'] == 0
    for name in SEAT_NAMES[:5]:
        assert part[name]['applied'] and part[name]['clear'] and part[name]['total'] == 1
        assert part[name]['award_count'] == 1

    port = await free_port()
    host_text, dup_text = await recovery_round(str(logdir), port, duplicate=True)
    print('RECOVERY_HOST', [ln for ln in host_text.splitlines()
                            if ln.startswith(('state=cleared', 'state=failed', 'store '))])
    post = {}
    for i, name in enumerate(SEAT_NAMES):
        info = seat_state(seats[name], awards[i], session, digest, stage, ticks)
        post[name] = info
        print(summary_line('RECOVERED', name, info))
        assert info['ledger'] == 'applied' and info['applied'] and info['clear']
        assert info['total'] == 1 and info['award_count'] == 1
        assert info['pouch'] == f'P21/{awards[i]}=1'
    assert post['guest-5']['total'] == 1 and part['guest-5']['total'] == 0
    assert all(post[name]['pouch'] == part[name]['pouch'] for name in SEAT_NAMES[:5])
    assert 'recover_applied_now=1' in (logdir / 'recovery-guest-5.log').read_text()
    assert 'recover_applied_now=0 already=1' in (logdir / 'recovery-guest-1.log').read_text()
    assert 'recover_applied_now=0 already=1' in dup_text
    # Duplicate reconnect must not add inventory a second time.
    assert post['guest-5']['pouch'] == f'P21/{awards[5]}=1' and post['guest-5']['total'] == 1
    host_final = [ln for ln in host_text.splitlines() if ln.startswith('state=cleared')][-1]
    print('RECOVERY_HOST_FINAL', host_final)
    assert 'recovered=6' in host_final and 'rejected=0' in host_final

    # Wrong-session and wrong-completion rejection on a fresh recovery host.
    port2 = await free_port()
    wrong, host_lines, host_text2 = await wrong_session_round(str(logdir), port2)
    for idx, (tag, (rc, row, unchanged)) in enumerate(zip(['session', 'digest'], wrong)):
        assert rc != 0, (tag, rc, row)
        assert '重连拒绝' in row and ('错局拒绝' in row or '会话不一致' in row or '结果不一致' in row), (tag, row)
        assert unchanged, tag
    host_final2 = host_lines[-1] if host_lines else ''
    print('WRONG_HOST_FINAL', host_final2)
    assert 'rejected=2' in host_final2, host_final2
    print('R4_RECOVERY PASS session=' + str(session) + ' digest=' + str(digest))


if __name__ == '__main__':
    try:
        aio.run(main())
    except Exception as e:
        print('R4_RECOVERY FAIL', repr(e))
        raise
