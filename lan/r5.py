"""R5 host-crash / host-Prepared / subset-recovery / consecutive-game reward checks.

Each client process only gets its own LAN_LEDGER + LAN_STORE directory.
Harness reads per-seat files only after processes exit. Modes:
  host_crash    real host process killed in Prepared then restarted (no reward)
  host_prepared host Prepared reverse adoption + only host&missing-seat reconnect
  consecutive   two consecutive games on the same seat dirs; old unclaimed game recovered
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
SEATS = ['host', 'guest-1', 'guest-2', 'guest-3', 'guest-4', 'guest-5']
CODE = terminal.CODE


def parse_lines(text):
    out = {}
    for line in text.splitlines():
        if '=' in line:
            k, v = line.split('=', 1)
            out[k] = v
    return out


def read_journal(path):
    p = Path(path)
    if not p.exists():
        return []
    text = p.read_text()
    blocks = []
    cur = []
    for line in text.splitlines():
        if line == 'HOD_SETTLE 1' or line == 'HOD_SETTLE 2':
            if cur:
                blocks.append(parse_lines('\n'.join(cur)))
            cur = [line]
        else:
            cur.append(line)
    if cur:
        blocks.append(parse_lines('\n'.join(cur)))
    return blocks


def read_store(seatdir):
    sd = Path(seatdir) / 'store'
    pouch = (sd / 'pouch').read_text().strip() if (sd / 'pouch').exists() else ''
    clear = (sd / 'clear').read_text() if (sd / 'clear').exists() else ''
    counts = {}
    total = 0
    if pouch.startswith('P21/'):
        for item in pouch[4:].split(','):
            if not item:
                continue
            k, n = item.split('=')
            counts[int(k)] = int(n)
            total += int(n)
    blocks = []
    cur = {}
    for line in clear.splitlines():
        if not line.strip():
            if cur:
                blocks.append(cur)
                cur = {}
            continue
        if '=' in line:
            k, v = line.split('=', 1)
            if k == 'session' and cur:
                blocks.append(cur)
                cur = {}
            cur[k] = v
    if cur:
        blocks.append(cur)
    keys = {(b.get('session'), b.get('digest'), b.get('ticks'), b.get('stage'), b.get('members'))
            for b in blocks}
    return {'pouch': pouch, 'counts': counts, 'total': total,
            'clear': clear, 'blocks': blocks, 'keys': keys, 'clear_keys': keys}


def key_of(rec):
    return (rec.get('session'), rec.get('digest'), rec.get('ticks'),
            rec.get('stage'), rec.get('members'))


def merge_counts(*texts):
    out = {}
    for text in texts:
        if not text.startswith('P21/'):
            continue
        for item in text[4:].split(','):
            if not item:
                continue
            k, n = item.split('=')
            out[int(k)] = out.get(int(k), 0) + int(n)
    return out


async def launch(role_args, port, seatdir, logpath, label, extra=None,
                 wait_for=None, timeout=30):
    env = dict(terminal.ENV)
    env['LAN_PORT'] = str(port)
    env['LAN_LEDGER'] = str(Path(seatdir) / 'settlement.ledger')
    env['LAN_STORE'] = str(Path(seatdir) / 'store')
    env['LAN_STORE_LABEL'] = label
    if extra:
        env.update({k: str(v) for k, v in extra.items()})
    out = Path(logpath).open('w')
    p = await aio.create_subprocess_exec(EXE, *role_args, stdout=out,
                                         stderr=aio.subprocess.STDOUT, env=env)
    if wait_for:
        end = time.monotonic() + 12
        while time.monotonic() < end:
            text = Path(logpath).read_text(errors='replace')
            if wait_for in text:
                return p, out
            if p.returncode is not None:
                raise RuntimeError(f'{logpath} exited early\n{text}')
            await aio.sleep(0.05)
        raise RuntimeError(f'{logpath} wait timeout {wait_for}\n{Path(logpath).read_text()}')
    try:
        await aio.wait_for(p.wait(), timeout)
    except aio.TimeoutError:
        p.kill()
        await p.wait()
        raise RuntimeError(f'{logpath} timeout\n{Path(logpath).read_text()}')
    out.close()
    return p, out


def summary(seatdir, name, award):
    journal = read_journal(Path(seatdir) / 'settlement.ledger')
    st = read_store(seatdir)
    rec = journal[-1] if journal else {}
    return {
        'name': name, 'journal': journal, 'rec': rec,
        'states': [r.get('state') for r in journal],
        'sessions': [r.get('session') for r in journal],
        'clear': st['clear'], 'clear_keys': st['keys'],
        'pouch': st['pouch'], 'counts': st['counts'], 'total': st['total'],
        'award': award, 'award_count': st['counts'].get(award, 0),
    }


def print_summary(label, info):
    print(f'{label} seat={info["name"]} ledger_states={",".join(info["states"])} '
          f'ledger_sessions={",".join(str(x) for x in info["sessions"])} '
          f'pouch_total={info["total"]} pouch={info["pouch"] or "P21/"} '
          f'award_count={info["award_count"]} clear_blocks={len(info["clear_keys"])}')


async def recovery_round(seats, logdir, launch_seats, window=2500, hold=400,
                         duplicate=None, prefix='recovery'):
    """Start a fresh recovery host and only the listed seat processes."""
    logs = Path(logdir)
    port = await free_port()
    host_log = logs / f'{prefix}-host.log'
    hp, ho = await launch(
        ['host', '127.0.0.1', CODE, '4', '--players', '6', '--recover'],
        port, seats['host'], host_log, prefix,
        {'LAN_RECOVER_WINDOW_MS': window, 'LAN_RECOVER_HOLD_MS': hold},
        wait_for='state=recovering')
    results = {}
    for name in launch_seats:
        if name == 'host':
            continue
        glog = logs / f'{prefix}-{name}.log'
        p, o = await launch(['join', '127.0.0.1', CODE, '4', '--recover'],
                            port, seats[name], glog, prefix, timeout=15)
        o.close()
        results[name] = (p.returncode, glog.read_text())
    if duplicate:
        dlog = logs / f'{prefix}-duplicate-{duplicate}.log'
        p, o = await launch(['join', '127.0.0.1', CODE, '4', '--recover'],
                            port, seats[duplicate], dlog, prefix + '_duplicate', timeout=15)
        o.close()
        results['duplicate'] = (p.returncode, dlog.read_text())
    try:
        await aio.wait_for(hp.wait(), window / 1000.0 + 8)
    except aio.TimeoutError:
        hp.kill()
        await hp.wait()
        raise RuntimeError('recovery host timeout\n' + host_log.read_text())
    ho.close()
    return host_log.read_text(), results


async def scenario_host_crash(logdir):
    print('== R5 host_crash (real host SIGKILL in Prepared, delayed Victory)')
    result = {}
    cleared, ndigest, rows = await terminal.run('host_crash_prepared', timeout=100,
                                                result_out=result, offline_recover=False)
    seats = result['seats']
    logs = Path(result['logdir'])
    print(f'HOST_CRASH_PARTITION cleared={cleared}/6 host={rows["host"]["state"]}')
    assert rows['host']['state'] == 'crashed', rows['host']
    for name in SEATS:
        led = read_journal(Path(seats[name]) / 'settlement.ledger')
        st = read_store(seats[name])
        print(f'PARTITION seat={name} states={[r.get("state") for r in led]} '
              f'pouch_total={st["total"]} clear_blocks={len(st["keys"])}')
        assert led and led[-1].get('state') == 'prepared', (name, led)
        assert st['total'] == 0 and not st['keys'], name
    # Restart host alone: Prepared with no committed peer must not pay out.
    hlog, res = await recovery_round(seats, logs, [], window=1500, prefix='crash_host_only')
    print('HOST_ONLY', [ln for ln in hlog.splitlines() if ln.startswith(('state=', 'store '))])
    assert 'state=failed' in hlog and '重连后仍未确认提交' in hlog, hlog
    # Restart host + missing seat: both Prepared, still no committed proof -> reject both.
    hlog2, res2 = await recovery_round(seats, logs, ['guest-5'], window=1500,
                                       prefix='crash_host_guest5')
    print('HOST_GUEST5', [ln for ln in hlog2.splitlines() if ln.startswith(('state=', 'store '))])
    assert 'state=failed' in hlog2 and 'rejected=1' in hlog2, hlog2
    assert res2['guest-5'][0] != 0 and '重连拒绝' in res2['guest-5'][1], res2['guest-5'][1]
    for name in SEATS:
        led = read_journal(Path(seats[name]) / 'settlement.ledger')
        st = read_store(seats[name])
        assert led[-1].get('state') == 'prepared' and st['total'] == 0
    print('R5_HOST_CRASH PASS no_reward_on_unconfirmed_prepared')


def snapshot_tree(src, dst):
    if Path(dst).exists():
        shutil.rmtree(dst)
    shutil.copytree(src, dst)


async def scenario_host_prepared(logdir):
    print('== R5 host_prepared (host Prepared reverse adoption + subset host/missing reconnect)')
    result = {}
    cleared, ndigest, rows = await terminal.run('commit_loss_c2s', timeout=100,
                                                result_out=result, offline_recover=False)
    seats = result['seats']
    logs = Path(result['logdir'])
    host_led0 = read_journal(Path(seats['host']) / 'settlement.ledger')[-1]
    session, digest = host_led0['session'], host_led0['digest']
    awards = [int(x) for x in host_led0['awards'].split(',')]
    print(f'PARTITION cleared={cleared}/6 session={session} digest={digest}')
    assert cleared == 5 and read_journal(Path(seats['guest-5']) / 'settlement.ledger')[-1]['state'] == 'prepared'
    # (a) Host crash-window disk state: Prepared journal, no store reward yet;
    # guest-1..4 are Applied/committed. Host must adopt from a committed peer.
    fixroot = Path(logdir) / 'host_prepared_fixture'
    if fixroot.exists():
        shutil.rmtree(fixroot)
    fixed = {}
    for name in SEATS:
        dst = fixroot / name
        shutil.copytree(seats[name], dst)
        fixed[name] = str(dst)
    hpath = Path(fixed['host']) / 'settlement.ledger'
    htext = hpath.read_text().replace('state=applied', 'state=prepared', 1)
    hpath.write_text(htext)
    shutil.rmtree(Path(fixed['host']) / 'store', ignore_errors=True)
    hlog, res = await recovery_round(fixed, logdir, ['guest-1'], window=1800,
                                     prefix='host_prepared_adopt')
    print('ADOPT_HOST', [ln for ln in hlog.splitlines() if ln.startswith(('state=', 'store '))])
    assert 'state=cleared' in hlog and 'recover_applied_now=1' in hlog and 'recovered=2' in hlog, hlog
    hled = read_journal(Path(fixed['host']) / 'settlement.ledger')[-1]
    hst = read_store(fixed['host'])
    g1st = read_store(fixed['guest-1'])
    assert hled['state'] == 'applied', hled
    assert hst['total'] == 1 and hst['counts'][awards[0]] == 1, hst
    assert key_of(hled) in hst['keys'], hst
    assert g1st['total'] == 1 and g1st['counts'][awards[1]] == 1, g1st
    # guest-1 already applied: reconnect must not merge again.
    assert 'recover_applied_now=0 already=1' in res['guest-1'][1], res['guest-1'][1]
    print_summary('ADOPT_HOST', summary(fixed['host'], 'host', awards[0]))

    # (b) Only host + missing-award seat reconnect: host already Applied,
    # guest-5 Prepared; host serves proof from its own journal; duplicate no-op.
    subroot = Path(logdir) / 'subset_fixture'
    if subroot.exists():
        shutil.rmtree(subroot)
    sub = {}
    for name in ['host', 'guest-5']:
        dst = subroot / name
        shutil.copytree(seats[name], dst)
        sub[name] = str(dst)
    host_before = read_store(sub['host'])
    guests_before = {n: read_store(seats[n]) for n in ['guest-1', 'guest-2', 'guest-3', 'guest-4']}
    hlog2, res2 = await recovery_round(sub, logdir, ['guest-5'], window=2500,
                                       prefix='subset', duplicate='guest-5')
    print('SUBSET_HOST', [ln for ln in hlog2.splitlines() if ln.startswith(('state=', 'store '))])
    print('SUBSET_G5', [ln for ln in res2['guest-5'][1].splitlines() if ln.startswith(('state=', 'store '))])
    print('SUBSET_DUP', [ln for ln in res2['duplicate'][1].splitlines() if ln.startswith(('state=', 'store '))])
    assert 'state=cleared' in hlog2 and 'recovered=2' in hlog2 and 'rejected=0' in hlog2, hlog2
    assert res2['guest-5'][0] == 0 and 'recover_applied_now=1' in res2['guest-5'][1], res2['guest-5'][1]
    assert res2['duplicate'][0] == 0 and 'recover_applied_now=0 already=1' in res2['duplicate'][1]
    g5 = read_store(sub['guest-5'])
    assert g5['total'] == 1 and g5['counts'][awards[5]] == 1, g5
    assert key_of(host_led0) in g5['clear_keys'], g5
    host_after = read_store(sub['host'])
    assert host_after['pouch'] == host_before['pouch'] and host_after['total'] == 1
    for n, before in guests_before.items():
        assert read_store(seats[n])['pouch'] == before['pouch'], n
    print_summary('SUBSET_GUEST5', summary(sub['guest-5'], 'guest-5', awards[5]))

    # (c) Old/wrong log: stale session or corrupt v1 journal must not pay out.
    wrong = Path(logdir) / 'stale_fixture'
    if wrong.exists():
        shutil.rmtree(wrong)
    shutil.copytree(sub['guest-5'], wrong)
    shutil.rmtree(wrong / 'store', ignore_errors=True)
    # remove recovered state so it looks like an old unclaimed log
    text = (wrong / 'settlement.ledger').read_text()
    text = text.replace(f'session={session}', f'session={int(session)+1}')
    (wrong / 'settlement.ledger').write_text(text)
    hrefused = Path(logdir) / 'host_for_stale'
    if hrefused.exists():
        shutil.rmtree(hrefused)
    shutil.copytree(sub['host'], hrefused)
    port = await free_port()
    hlog3 = Path(logdir) / 'stale-host.log'
    hp, ho = await launch(['host', '127.0.0.1', CODE, '4', '--players', '6', '--recover'],
                          port, hrefused, hlog3, 'stale_host',
                          {'LAN_RECOVER_WINDOW_MS': 1200, 'LAN_RECOVER_HOLD_MS': 200},
                          wait_for='state=recovering')
    slog = Path(logdir) / 'stale-guest.log'
    p, o = await launch(['join', '127.0.0.1', CODE, '4', '--recover'],
                        port, wrong, slog, 'stale_guest', timeout=10)
    o.close()
    await aio.wait_for(hp.wait(), 8)
    ho.close()
    stext = slog.read_text()
    print('STALE_GUEST', [ln for ln in stext.splitlines() if ln.startswith(('state=', 'store '))])
    assert p.returncode != 0 and '错局拒绝：房间会话不一致' in stext, stext
    assert read_store(wrong)['total'] == 0
    # v1 old ledger without seat/earned must be refused locally.
    v1dir = Path(logdir) / 'v1_fixture'
    if v1dir.exists():
        shutil.rmtree(v1dir)
    v1dir.mkdir(parents=True)
    v1 = ('HOD_SETTLE 1\nsession=1\nstage=3\nhard=0\nticks=2691\n'
          'digest=123\nmembers=6\nclaimed=63\nstate=prepared\n'
          'awards=1,2,3,4,5,6\n')
    (v1dir / 'settlement.ledger').write_text(v1)
    v1log = Path(logdir) / 'v1.log'
    p1, o1 = await launch(['join', '127.0.0.1', CODE, '4', '--recover'],
                          port, v1dir, v1log, 'v1_guest', timeout=10)
    o1.close()
    v1text = v1log.read_text()
    print('V1_GUEST', [ln for ln in v1text.splitlines() if ln.startswith('state=')])
    assert p1.returncode != 0 and '旧版日志' in v1text, v1text
    print('R5_HOST_PREPARED PASS host_adopt=1 subset_reconnect=1 stale_rejected=1')


async def scenario_consecutive(logdir):
    print('== R5 consecutive (game1 missing reward, game2 same seat dirs, recover old game1)')
    seatsroot = Path(logdir) / 'seats'
    if seatsroot.exists():
        shutil.rmtree(seatsroot)
    seatsroot.mkdir(parents=True)
    seats = {n: str(seatsroot / n) for n in SEATS}
    r1 = {}
    cleared1, nd1, rows1 = await terminal.run('commit_loss_c2s', timeout=100,
                                              result_out=r1, offline_recover=False,
                                              seat_root=str(seatsroot))
    logdir1 = Path(r1['logdir'])
    assert r1['seats'] == seats
    led1 = {n: read_journal(Path(seats[n]) / 'settlement.ledger') for n in SEATS}
    assert len(led1['host']) == 1 and led1['host'][0]['state'] == 'applied'
    assert led1['guest-5'][0]['state'] == 'prepared'
    g1_key = key_of(led1['host'][0])
    g1_awards = [int(x) for x in led1['host'][0]['awards'].split(',')]
    g1_earned = {n: led1[n][0].get('earned', '') for n in SEATS}
    print(f'GAME1 cleared={cleared1}/6 session={led1["host"][0]["session"]} key={g1_key}')
    # snapshot game1 private dirs for stale-copy checks
    snap = logdir / 'game1-snapshot'
    if snap.exists():
        shutil.rmtree(snap)
    shutil.copytree(seatsroot, snap)

    r2 = {}
    cleared2, nd2, rows2 = await terminal.run('clean', timeout=110, result_out=r2,
                                              offline_recover=False,
                                              seat_root=str(seatsroot))
    logdir2 = Path(r2['logdir'])
    assert r2['seats'] == seats
    led2 = {n: read_journal(Path(seats[n]) / 'settlement.ledger') for n in SEATS}
    assert len(led2['host']) == 2, led2['host']
    g2 = led2['host'][-1]
    g2_key = key_of(g2)
    g2_awards = [int(x) for x in g2['awards'].split(',')]
    assert cleared2 == 6 and g2['state'] == 'applied'
    assert g2_key != g1_key
    print(f'GAME2 cleared={cleared2}/6 session={g2["session"]} key={g2_key}')
    assert len(led2['guest-5']) == 2 and led2['guest-5'][0]['state'] == 'prepared' \
        and led2['guest-5'][1]['state'] == 'applied', led2['guest-5']
    for name in SEATS:
        assert len(led2[name]) >= 2, (name, led2[name])
        old = [r for r in led2[name] if key_of(r) == g1_key]
        assert old and old[0]['state'] == ('prepared' if name == 'guest-5' else 'applied'), (name, old)
        assert old[0].get('earned') == g1_earned[name], name
        assert led2[name][-1]['state'] == 'applied'
        st2 = read_store(seats[name])
        if name == 'guest-5':
            # game1 was never applied for the missing seat; only game2 is paid.
            expected = merge_counts(led2[name][-1].get('earned', ''))
        else:
            expected = merge_counts(g1_earned[name], led2[name][-1].get('earned', ''))
        assert st2['counts'] == expected, (name, st2['counts'], expected)
        assert g2_key in st2['clear_keys'], name
        if name == 'guest-5':
            assert g1_key not in st2['clear_keys'], name
        else:
            assert g1_key in st2['clear_keys'], name
        print(f'AFTER_GAME2 seat={name} states={[r["state"] for r in led2[name]]} '
              f'pouch_total={st2["total"]} pouch={st2["pouch"]} '
              f'clear_blocks={len(st2["clear_keys"])} old_record_preserved=1')
    host_before = read_store(seats['host'])
    g5_before = read_store(seats['guest-5'])
    host_led_before = read_journal(Path(seats['host']) / 'settlement.ledger')
    # Recover only host + missing seat: guest-5 picks its older Prepared game1.
    hlog, res = await recovery_round(seats, logdir, ['guest-5'], window=2500,
                                     prefix='consecutive_old', duplicate='guest-5')
    print('OLD_RECOVER_HOST', [ln for ln in hlog.splitlines() if ln.startswith(('state=', 'store '))])
    print('OLD_RECOVER_G5', [ln for ln in res['guest-5'][1].splitlines() if ln.startswith(('state=', 'store '))])
    print('OLD_RECOVER_DUP', [ln for ln in res['duplicate'][1].splitlines() if ln.startswith(('state=', 'store '))])
    assert 'state=cleared' in hlog and 'recovered=2' in hlog and 'rejected=0' in hlog, hlog
    assert res['guest-5'][0] == 0 and 'recover_applied_now=1' in res['guest-5'][1], res['guest-5'][1]
    assert res['duplicate'][0] == 0 and 'recover_applied_now=0 already=1' in res['duplicate'][1]
    led3 = read_journal(Path(seats['guest-5']) / 'settlement.ledger')
    assert len(led3) == 2 and all(r['state'] == 'applied' for r in led3), led3
    g5_after = read_store(seats['guest-5'])
    expected = merge_counts(g5_before['pouch'], g1_earned['guest-5'])
    assert g5_after['counts'] == expected and g5_after['total'] == g5_before['total'] + 1, g5_after
    assert g1_key in g5_after['clear_keys'] and g2_key in g5_after['clear_keys']
    host_after = read_store(seats['host'])
    assert host_after['pouch'] == host_before['pouch'] and host_after['total'] == host_before['total']
    assert read_journal(Path(seats['host']) / 'settlement.ledger') == host_led_before
    print_summary('OLD_RECOVERED', summary(seats['guest-5'], 'guest-5', g1_awards[5]))
    print_summary('HOST_UNCHANGED', summary(seats['host'], 'host', g2_awards[0]))
    # Old ledger copy from game1 snapshot against another recovery host from a
    # different session must be rejected and leave store untouched.
    stale = Path(logdir) / 'stale_guest5'
    if stale.exists():
        shutil.rmtree(stale)
    shutil.copytree(snap / 'guest-5', stale)
    shutil.rmtree(stale / 'store', ignore_errors=True)
    # snapshot guest-5 was Prepared; mutate session to ensure foreign old log.
    text = (stale / 'settlement.ledger').read_text().replace(
        f'session={led1["guest-5"][0]["session"]}', f'session={int(led1["guest-5"][0]["session"])+7}')
    (stale / 'settlement.ledger').write_text(text)
    stale_host = Path(logdir) / 'stale_host_dir'
    if stale_host.exists():
        shutil.rmtree(stale_host)
    shutil.copytree(seatsroot / 'host', stale_host)
    port = await free_port()
    hlog2 = Path(logdir) / 'stale2-host.log'
    hp, ho = await launch(['host', '127.0.0.1', CODE, '4', '--players', '6', '--recover'],
                          port, stale_host, hlog2, 'stale2_host',
                          {'LAN_RECOVER_WINDOW_MS': 1200, 'LAN_RECOVER_HOLD_MS': 200},
                          wait_for='state=recovering')
    slog = Path(logdir) / 'stale2-guest.log'
    p, o = await launch(['join', '127.0.0.1', CODE, '4', '--recover'],
                        port, stale, slog, 'stale2_guest', timeout=10)
    o.close()
    await aio.wait_for(hp.wait(), 8)
    ho.close()
    st = slog.read_text()
    print('STALE_OLD_GUEST', [ln for ln in st.splitlines() if ln.startswith('state=')])
    assert p.returncode != 0 and '错局拒绝：房间会话不一致' in st, st
    assert read_store(stale)['total'] == 0
    print('R5_CONSECUTIVE PASS old_ledger_preserved=1 old_unclaimed_recovered=1 no_cross_game_mix=1')


async def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'host_crash'
    logdir = HERE / 'private' / f'r5-{mode}-{int(time.time())}'
    logdir.mkdir(parents=True, exist_ok=True)
    print(f'R5 logdir={logdir}')
    if mode == 'host_crash':
        await scenario_host_crash(logdir)
    elif mode == 'host_prepared':
        await scenario_host_prepared(logdir)
    elif mode == 'consecutive':
        await scenario_consecutive(logdir)
    else:
        raise SystemExit('usage: r5.py host_crash|host_prepared|consecutive')


if __name__ == '__main__':
    try:
        aio.run(main())
    except Exception as e:
        print('R5 FAIL', repr(e))
        raise
