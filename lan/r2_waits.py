"""Per-seat wait-source measurement under identical delayed injection.

Applies the same 11 ms one-way relay delay to every guest direction, then
reports each seat's wake/write/read/wait/sim percentiles and the host-side
per-seat arrival/read offsets. Runs baseline and new binaries on the same input.
"""
import asyncio as aio
import os
import statistics as st
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import sync

HERE = Path(__file__).resolve().parent
os.chdir(HERE)


def fault(direction, seat, frame):
    return {'delay_ms': 11}


def parse_stages(line):
    return sync.parse(line)


async def one(exe, label, target=241, trials=2):
    sync.EXE = os.path.abspath(exe)
    rows = []
    for t in range(trials):
        results, errs, codes = await sync.run_trial(
            f'{label}-d11-{t}', target=target, fault=fault, timeout=40, quiet=True)
        stages = sync.LAST_STAGES
        hits = [sync.parse(r) for r in results if r.startswith('result ')]
        stg = [parse_stages(x) for x in stages if x]
        assert len(hits) == 6 and len(stg) == 6, (len(hits), len(stg), errs)
        row = {'trial': t + 1, 'hits': hits, 'stages': stg}
        rows.append(row)
    print(f'== waits label={label} delay_each_dir_ms=11 trials={trials} target={target}')
    for seat in range(6):
        def med(key, cast=float):
            vals = []
            for r in rows:
                h = r['hits'][seat]
                vals.append(cast(h[key]))
            return st.median(vals)
        def smed(key):
            vals = []
            for r in rows:
                s = r['stages'][seat]
                vals.append(int(s[key]) if key in s else 0)
            return st.median(vals)
        print(f'seat={seat} '
              f'wake_p99_us={smed("wake_p99")} wake_max_us={smed("wake_max")} '
              f'write_p99_us={smed("write_p99")} write_max_us={smed("write_max")} '
              f'read_p99_us={smed("read_p99")} wait_p99_us={smed("wait_p99")} wait_max_us={smed("wait_max")} '
              f'sim_p99_us={smed("sim_p99")} '
              f'slowest60_us={med("slowest60_us")} p99_tick_us={med("p99_tick_us")} '
              f'gaps={med("gaps")} net_avg_us={int(med("net_us")/med("turns"))}')
    host = [r['stages'][0] for r in rows]
    for i in range(1, 6):
        avg = st.median(int(r[f's{i}_arrive_avg']) for r in host)
        mx = st.median(int(r[f's{i}_arrive_max']) for r in host)
        p99 = st.median(int(r[f's{i}_arrive_p99']) for r in host)
        rd = st.median(int(r[f's{i}_read_max']) for r in host)
        print(f'host_seat={i} arrive_avg_us={avg} arrive_max_us={mx} arrive_p99_us={p99} read_max_us={rd}')


async def main():
    await one('./private/sync-r1', 'r1-base')
    await one('./private/sync', 'r2-new')


if __name__ == '__main__':
    aio.run(main())
