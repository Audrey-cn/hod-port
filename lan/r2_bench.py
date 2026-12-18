"""R2 repeated six-process benchmark: same inputs, wall clock and total CPU.

Usage: python3 -B r2_bench.py <label> <exe> <scenario> [trials] [target]
scenarios: normal, burst, stall, slow
"""
import asyncio as aio
import os
import resource
import statistics as st
import sys
import time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import sync

HERE = Path(__file__).resolve().parent
os.chdir(HERE)


def scenario_fault(scenario):
    if scenario == 'burst':
        state = {'done': set()}

        def fault(direction, seat, frame):
            if direction[0] == 's2c' and frame.index == 80 and seat not in state['done']:
                state['done'].add(seat)
                return {'delay_ms': 180}
            return None
        return fault, {}, 0, 4
    if scenario == 'slow':
        def fault(direction, seat, frame):
            if direction[0] == 's2c':
                return {'delay_ms': 100}
            return None
        return fault, {'SYNC_LATE': '1'}, 0, 4
    if scenario == 'stall':
        return None, {}, 360, 4
    return None, {}, 0, 4


def children_cpu():
    r = resource.getrusage(resource.RUSAGE_CHILDREN)
    return r.ru_utime + r.ru_stime


async def main():
    label, exe, scenario = sys.argv[1], sys.argv[2], sys.argv[3]
    trials = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    target = int(sys.argv[5]) if len(sys.argv) > 5 else (900 if scenario == 'slow' else 241)
    sync.EXE = os.path.abspath(exe)
    fault, extra_env, stall_ms, stall_seat = scenario_fault(scenario)
    rows_out = []
    for t in range(1, trials + 1):
        # Fresh fault state per trial.
        fault, extra_env, stall_ms, stall_seat = scenario_fault(scenario)
        cpu0 = children_cpu()
        wall0 = time.monotonic()
        results, errs, codes = await sync.run_trial(
            f'{label}-{scenario}-{t}', target=target, fault=fault,
            stall_ms=stall_ms, stall_seat=stall_seat, env_extra=extra_env,
            timeout=70, quiet=True)
        wall = time.monotonic() - wall0
        cpu = children_cpu() - cpu0
        hits = [sync.parse(r) for r in results if r.startswith('result ')]
        if len(hits) != 6:
            print(f'RUN label={label} scenario={scenario} trial={t} ERROR hits={len(hits)} codes={codes} errs={[e.strip() for e in errs]}')
            continue
        row = {
            'label': label, 'scenario': scenario, 'trial': t,
            'digest': ','.join(sorted({h['digest'] for h in hits})),
            'swings': ','.join(sorted({h['swings'] for h in hits})),
            'ticks': sorted({h['ticks'] for h in hits})[0],
            'clock_s': float(st.mean(float(h['seconds']) for h in hits)),
            'speed': float(st.mean(float(h['speed']) for h in hits)),
            'slowest60_us': max(int(h['slowest60_us']) for h in hits),
            'p99_tick_us': max(int(h['p99_tick_us']) for h in hits),
            'max_tick_us': max(int(h['max_tick_us']) for h in hits),
            'peak_debt': max(int(h['peak_debt']) for h in hits),
            'max_seen_debt': max(int(h['max_seen_debt']) for h in hits),
            'sample_age_p99_ms': max(int(h['sample_age_p99_ms']) for h in hits),
            'max_sample_age_ms': max(int(h['max_sample_age_ms']) for h in hits),
            'apply_age_p99_ms': max(int(h.get('apply_age_p99_ms', 0)) for h in hits),
            'max_apply_age_ms': max(int(h.get('max_apply_age_ms', 0)) for h in hits),
            'drain_after_peak_ms': max(float(h['drain_after_peak_ms']) for h in hits),
            'blocked_total_ms': max(int(h['blocked_total_ms']) for h in hits),
            'max_blocked_ms': max(int(h['max_blocked_ms']) for h in hits),
            'wall_s': wall, 'cpu_s': cpu, 'cpu_pct_1core': 100.0 * cpu / wall,
        }
        rows_out.append(row)
        print('RUN ' + ' '.join(f'{k}={row[k]}' for k in row), flush=True)
    if rows_out:
        fields = ['clock_s', 'speed', 'slowest60_us', 'p99_tick_us', 'max_tick_us', 'peak_debt',
                  'max_seen_debt', 'sample_age_p99_ms', 'max_sample_age_ms', 'apply_age_p99_ms',
                  'max_apply_age_ms', 'drain_after_peak_ms', 'blocked_total_ms',
                  'max_blocked_ms', 'wall_s', 'cpu_s', 'cpu_pct_1core']
        agg = []
        for k in fields:
            vals = [r[k] for r in rows_out]
            agg.append(f'{k}_med={st.median(vals):.3f}')
            agg.append(f'{k}_max={max(vals):.3f}')
        print(f'SUMMARY label={label} scenario={scenario} trials={len(rows_out)} '
              f'digest={rows_out[0]["digest"]} swings={rows_out[0]["swings"]} ' + ' '.join(agg), flush=True)


if __name__ == '__main__':
    aio.run(main())
