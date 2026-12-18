"""R6 persistence scenarios: three consecutive games, crash-after-pouch
restart, truncated ledger tail preservation and R5 old-unclaimed recovery.

Each client process only receives its own private seat directory. Harness
reads per-seat files only after processes exit.
Modes: multi3 | crash_corrupt
"""
import asyncio as aio
import os
import shutil
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import terminal
import r5
from faultrelay import free_port

HERE = Path(__file__).resolve().parent
os.chdir(HERE)
SEATS = r5.SEATS
CODE = terminal.CODE
EXE = r5.EXE


def copy_dir(src, dst):
    if Path(dst).exists():
        shutil.rmtree(dst)
    shutil.copytree(src, dst)


async def recovery(seats, logdir, guests, window=2200, hold=300,
                   duplicate=None, prefix='rec', host_extra=None):
    logs = Path(logdir)
    port = await free_port()
    host_log = logs / f'{prefix}-host.log'
    hextra = {'LAN_RECOVER_WINDOW_MS': window, 'LAN_RECOVER_HOLD_MS': hold}
    if host_extra:
        hextra.update(host_extra)
    hp, ho = await r5.launch(
        ['host', '127.0.0.1', CODE, '4', '--players', '6', '--recover'],
        port, seats['host'], host_log, prefix, hextra, wait_for='state=recovering')
    results = {}
    for item in guests:
        name, extra = item if isinstance(item, tuple) else (item, None)
        glog = logs / f'{prefix}-{name}.log'
        p, o = await r5.launch(['join', '127.0.0.1', CODE, '4', '--recover'],
                               port, seats[name], glog, prefix, extra, timeout=15)
        o.close()
        results[name] = (p.returncode, glog.read_text())
    if duplicate:
        dlog = logs / f'{prefix}-duplicate-{duplicate}.log'
        p, o = await r5.launch(['join', '127.0.0.1', CODE, '4', '--recover'],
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


def journal_of(seatdir):
    return r5.read_journal(Path(seatdir) / 'settlement.ledger')


async def scenario_multi3(logdir):
    print('== R6 multi3 (three consecutive games on same seat dirs, recover old game1)')
    seatsroot = Path(logdir) / 'seats'
    if seatsroot.exists():
        shutil.rmtree(seatsroot)
    seatsroot.mkdir(parents=True)
    seats = {n: str(seatsroot / n) for n in SEATS}
    earned = {}
    keys = {}
    r1 = {}
    cleared1, _, _ = await terminal.run('commit_loss_c2s', timeout=100,
                                        result_out=r1, offline_recover=False,
                                        seat_root=str(seatsroot))
    led1 = {n: journal_of(seats[n]) for n in SEATS}
    assert cleared1 == 5 and led1['host'][0]['state'] == 'applied' and \
        led1['guest-5'][0]['state'] == 'prepared'
    keys['g1'] = r5.key_of(led1['host'][0])
    earned['g1'] = {n: led1[n][0].get('earned', '') for n in SEATS}
    for game in (2, 3):
        res = {}
        c, _, _ = await terminal.run('clean', timeout=110, result_out=res,
                                     offline_recover=False, seat_root=str(seatsroot))
        assert c == 6
        led = {n: journal_of(seats[n]) for n in SEATS}
        assert len(led['host']) == game, (game, led['host'])
        keys[f'g{game}'] = r5.key_of(led['host'][-1])
        earned[f'g{game}'] = {n: led[n][-1].get('earned', '') for n in SEATS}
        print(f'GAME{game} cleared={c}/6 session={led["host"][-1]["session"]} '
              f'key={keys[f"g{game}"]}')
    assert len({keys[k] for k in ('g1', 'g2', 'g3')}) == 3, keys
    led = {n: journal_of(seats[n]) for n in SEATS}
    for n in SEATS:
        states = [r['state'] for r in led[n]]
        expect = ['prepared', 'applied', 'applied'] if n == 'guest-5' else ['applied'] * 3
        assert states == expect, (n, states)
        old = [r for r in led[n] if r5.key_of(r) == keys['g1']]
        assert old and old[0]['state'] == ('prepared' if n == 'guest-5' else 'applied')
        assert old[0].get('earned') == earned['g1'][n], n
        st = r5.read_store(seats[n])
        if n == 'guest-5':
            exp = r5.merge_counts(earned['g2'][n], earned['g3'][n])
            assert st['counts'] == exp and st['total'] == 2, (n, st)
            assert keys['g1'] not in st['keys'] and keys['g2'] in st['keys'] and keys['g3'] in st['keys']
        else:
            exp = r5.merge_counts(earned['g1'][n], earned['g2'][n], earned['g3'][n])
            assert st['counts'] == exp and st['total'] == 3, (n, st)
            assert all(keys[k] in st['keys'] for k in ('g1', 'g2', 'g3'))
        print(f'AFTER_GAME3 seat={n} states={states} pouch_total={st["total"]} '
              f'pouch={st["pouch"]} clear_blocks={len(st["keys"])} old_game1_preserved=1')
    host_before = r5.read_store(seats['host'])
    host_journal_before = journal_of(seats['host'])
    g5_before = r5.read_store(seats['guest-5'])
    hlog, res = await recovery(seats, logdir, ['guest-5'], window=2500,
                               duplicate='guest-5', prefix='multi3_old')
    print('OLD_GAME1_HOST', [ln for ln in hlog.splitlines() if ln.startswith(('state=', 'store '))])
    print('OLD_GAME1_G5', [ln for ln in res['guest-5'][1].splitlines() if ln.startswith(('state=', 'store '))])
    print('OLD_GAME1_DUP', [ln for ln in res['duplicate'][1].splitlines() if ln.startswith(('state=', 'store '))])
    assert res['guest-5'][0] == 0 and 'recover_applied_now=1' in res['guest-5'][1], res['guest-5'][1]
    assert res['duplicate'][0] == 0 and 'recover_applied_now=0 already=1' in res['duplicate'][1]
    assert 'state=cleared' in hlog and 'rejected=0' in hlog
    g5_after = r5.read_store(seats['guest-5'])
    exp = r5.merge_counts(earned['g1']['guest-5'], earned['g2']['guest-5'], earned['g3']['guest-5'])
    assert g5_after['counts'] == exp and g5_after['total'] == 3, g5_after
    assert all(keys[k] in g5_after['keys'] for k in ('g1', 'g2', 'g3'))
    led3 = journal_of(seats['guest-5'])
    assert len(led3) == 3 and all(r['state'] == 'applied' for r in led3), led3
    assert r5.read_store(seats['host'])['pouch'] == host_before['pouch']
    assert journal_of(seats['host']) == host_journal_before
    print(f'OLD_GAME1_RECOVERED seat=guest-5 states={[r["state"] for r in led3]} '
          f'pouch_total={g5_after["total"]} pouch={g5_after["pouch"]} '
          f'clear_blocks={len(g5_after["keys"])}')
    print('R6_MULTI3 PASS games=3 old_unclaimed_recovered=1 no_duplicate=1')


async def scenario_crash_corrupt(logdir):
    print('== R6 crash_corrupt (crash after pouch write + truncated tail preservation)')
    seatsroot = Path(logdir) / 'seats'
    if seatsroot.exists():
        shutil.rmtree(seatsroot)
    seatsroot.mkdir(parents=True)
    seats = {n: str(seatsroot / n) for n in SEATS}
    res = {}
    cleared, _, _ = await terminal.run('commit_loss_c2s', timeout=100,
                                       result_out=res, offline_recover=False,
                                       seat_root=str(seatsroot))
    assert cleared == 5
    host_led = journal_of(seats['host'])[0]
    awards = [int(x) for x in host_led['awards'].split(',')]
    host_store_before = r5.read_store(seats['host'])
    host_led_before = journal_of(seats['host'])
    assert journal_of(seats['guest-5'])[0]['state'] == 'prepared'

    # (a) Crash immediately after writing pouch (pending intent + pouch written,
    # clear not appended, ledger still Committed).
    crashroot = Path(logdir) / 'crash_fixture'
    crash = {}
    for n in ['host', 'guest-5']:
        dst = crashroot / n
        copy_dir(seats[n], dst)
        crash[n] = str(dst)
    hlog, cres = await recovery(crash, logdir, [('guest-5', {'LAN_CRASH_AFTER_POUCH': '1'})],
                                window=2200, prefix='crash1')
    rc, gtext = cres['guest-5']
    print('CRASH1_GUEST rc=' + str(rc))
    assert rc != 0, rc
    cled = journal_of(crash['guest-5'])[0]
    cstore = r5.read_store(crash['guest-5'])
    pending = Path(crash['guest-5']) / 'store' / 'pending'
    print(f'AFTER_POUCH_CRASH ledger={cled.get("state")} pouch_total={cstore["total"]} '
          f'pouch={cstore["pouch"]} clear_has_key={int(r5.key_of(cled) in cstore["keys"])} '
          f'pending={int(pending.exists())}')
    assert cled['state'] == 'committed', cled
    assert cstore['total'] == 1 and cstore['counts'][awards[5]] == 1, cstore
    assert r5.key_of(cled) not in cstore['keys'], cstore
    assert pending.exists(), 'pending intent missing after crash'
    assert r5.read_store(crash['host'])['pouch'] == host_store_before['pouch']
    # Restart host+seat5: pending after-hash must finalize clear without
    # merging the reward a second time, then apply the ledger once.
    hlog2, cres2 = await recovery(crash, logdir, ['guest-5'], window=2200,
                                  duplicate='guest-5', prefix='crash2')
    print('RESTART_HOST', [ln for ln in hlog2.splitlines() if ln.startswith(('state=', 'store '))])
    print('RESTART_G5', [ln for ln in cres2['guest-5'][1].splitlines() if ln.startswith(('state=', 'store '))])
    print('RESTART_DUP', [ln for ln in cres2['duplicate'][1].splitlines() if ln.startswith(('state=', 'store '))])
    assert cres2['guest-5'][0] == 0 and 'recover_applied_now=1' in cres2['guest-5'][1], cres2['guest-5'][1]
    assert cres2['duplicate'][0] == 0 and 'recover_applied_now=0 already=1' in cres2['duplicate'][1]
    cled2 = journal_of(crash['guest-5'])[0]
    cstore2 = r5.read_store(crash['guest-5'])
    assert cled2['state'] == 'applied', cled2
    assert cstore2['total'] == 1 and cstore2['counts'][awards[5]] == 1, cstore2
    assert r5.key_of(cled2) in cstore2['keys']
    assert not pending.exists(), 'pending intent not cleared after restart'
    assert r5.read_store(crash['host'])['pouch'] == host_store_before['pouch']
    print(f'AFTER_POUCH_RESTART ledger=applied pouch_total={cstore2["total"]} '
          f'pouch={cstore2["pouch"]} clear_blocks={len(cstore2["keys"])} pending=0')

    # (b) Truncated tail after a valid unclaimed record + leftover truncated
    # .tmp must not lose the valid record or original bytes.
    corruptroot = Path(logdir) / 'corrupt_fixture'
    corrupt = {}
    for n in ['host', 'guest-5']:
        dst = corruptroot / n
        copy_dir(seats[n], dst)
        corrupt[n] = str(dst)
    gled_path = Path(corrupt['guest-5']) / 'settlement.ledger'
    original = gled_path.read_text()
    truncated = original + ('HOD_SETTLE 2\nsession=999\nstage=3\nhard=0\n'
                            'ticks=2691\ndigest=1\npartial_corrupt_marker\n')
    gled_path.write_text(truncated)
    (Path(corrupt['guest-5']) / 'settlement.ledger.tmp').write_text(
        'HOD_SETTLE 2\nsession=777\npartial_tmp_marker')
    assert journal_of(corrupt['guest-5'])[0]['state'] == 'prepared'
    # harness reader sees valid prefix; recovery must select that record
    hlog3, cres3 = await recovery(corrupt, logdir, ['guest-5'], window=2200,
                                  prefix='corrupt')
    print('CORRUPT_HOST', [ln for ln in hlog3.splitlines() if ln.startswith(('state=', 'store '))])
    print('CORRUPT_G5', [ln for ln in cres3['guest-5'][1].splitlines() if ln.startswith(('state=', 'store '))])
    assert cres3['guest-5'][0] == 0 and 'recover_applied_now=1' in cres3['guest-5'][1], cres3['guest-5'][1]
    cled3 = journal_of(corrupt['guest-5'])
    cstore3 = r5.read_store(corrupt['guest-5'])
    bak_path = Path(str(gled_path) + '.bak')
    bak = bak_path.read_text() if bak_path.exists() else ''
    main = gled_path.read_text()
    assert len(cled3) == 1 and cled3[0]['state'] == 'applied', cled3
    assert 'partial_corrupt_marker' not in main and 'session=999' not in main
    assert 'partial_corrupt_marker' in bak and 'session=999' in bak, 'corrupt original not backed up'
    assert original.split('state=')[1].split()[0] in bak
    assert cstore3['total'] == 1 and cstore3['counts'][awards[5]] == 1, cstore3
    assert r5.key_of(cled3[0]) in cstore3['keys']
    assert r5.read_store(corrupt['host'])['pouch'] == host_store_before['pouch']
    print(f'CORRUPT_TAIL_RECOVERED ledger_state={cled3[0]["state"]} pouch_total={cstore3["total"]} '
          f'pouch={cstore3["pouch"]} backup_has_original=1 clear_blocks={len(cstore3["keys"])}')

    # (c) Truncated/foreign-only ledger: valid old records must be preserved and
    # incomplete bytes backed up, never silently discarded or merged.
    only = Path(logdir) / 'trailing_only_fixture' / 'guest-5'
    copy_dir(seats['guest-5'], only)
    raw = (only / 'settlement.ledger').read_text()
    (only / 'settlement.ledger').write_text(raw + 'GARBAGE_PARTIAL_TAIL\n')
    assert journal_of(only)[0]['state'] == 'prepared'
    # A fresh host session id will reject it, but local read still must keep old
    # valid record and while backing up tail on next prepare (normal new game).
    # Use SettlementLedger via a tiny in-process check is in ledger_test; here
    # verify stale old session copy cannot pay out.
    stale = Path(logdir) / 'stale_guest5'
    copy_dir(seats['guest-5'], stale)
    stxt = (stale / 'settlement.ledger').read_text().replace(
        f'session={host_led["session"]}', f'session={int(host_led["session"])+3}', 1)
    (stale / 'settlement.ledger').write_text(stxt)
    stale_host = Path(logdir) / 'stale_host'
    copy_dir(seats['host'], stale_host)
    port = await free_port()
    hlog4 = Path(logdir) / 'stale-host.log'
    hp, ho = await r5.launch(['host', '127.0.0.1', CODE, '4', '--players', '6', '--recover'],
                             port, stale_host, hlog4, 'stale_host',
                             {'LAN_RECOVER_WINDOW_MS': 1200, 'LAN_RECOVER_HOLD_MS': 200},
                             wait_for='state=recovering')
    slog = Path(logdir) / 'stale-guest.log'
    p, o = await r5.launch(['join', '127.0.0.1', CODE, '4', '--recover'],
                           port, stale, slog, 'stale_guest', timeout=10)
    o.close()
    await aio.wait_for(hp.wait(), 8)
    ho.close()
    st = slog.read_text()
    print('STALE_OLD_GUEST', [ln for ln in st.splitlines() if ln.startswith('state=')])
    assert p.returncode != 0 and '错局拒绝：房间会话不一致' in st, st
    assert r5.read_store(stale)['total'] == 0
    assert journal_of(seats['host']) == host_led_before
    print('R6_CRASH_CORRUPT PASS crash_after_pouch_once=1 corrupt_tail_preserved=1 stale_rejected=1')


async def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'multi3'
    logdir = HERE / 'private' / f'r6-{mode}-{int(time.time())}'
    logdir.mkdir(parents=True, exist_ok=True)
    print(f'R6 logdir={logdir}')
    if mode == 'multi3':
        await scenario_multi3(logdir)
    elif mode == 'crash_corrupt':
        await scenario_crash_corrupt(logdir)
    else:
        raise SystemExit('usage: r6.py multi3|crash_corrupt')


if __name__ == '__main__':
    try:
        aio.run(main())
    except Exception as e:
        print('R6 FAIL', repr(e))
        raise
