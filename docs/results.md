# Results

## CoreMark on an RV32IM core

The simulator was used to size the caches of a [5-stage RV32IM core](https://github.com/ghostNotFounded/RISC-V). The input traces were dumped from CoreMark running on the RTL in Verilator: 1.3M accesses for CoreMark 2K and 9.4M for CoreMark 6K. The full study is in [that repo's docs/benchmarks.md](https://github.com/ghostNotFounded/RISC-V/blob/main/docs/benchmarks.md).

| I + D L1s, 2-way, 32 B lines | Workload | LRU | SRRIP | SHiP | Hawkeye | OPT |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| 1 KB + 1 KB | CoreMark 6K | 2.036 | 2.008 | 1.988 | **1.961** | 1.806 |
| 2 KB + 2 KB | CoreMark 6K | 1.428 | 1.427 | 1.426 | **1.422** | 1.412 |
| 4 KB + 4 KB | CoreMark 6K | 1.373 | 1.373 | 1.373 | **1.372** | 1.368 |

Values are total CPI. The RISC-V repo's `bench/policy_compare.py` takes csim's block-transfer counts, charges each fill or writeback 20 cycles of memory latency plus 8 bus beats, and adds that to the core's zero-latency CPI of 1.353.

- **Capacity matters more than policy.** At 2 KB, the best policy (Hawkeye) removes 9% of misses. Doubling to 4 KB with LRU removes 75%.
- **Hawkeye closes up to 52% of the LRU-to-OPT miss gap** on small 2-way caches. At the 4 KB design point, every policy is within 0.01 CPI of LRU.
- **L2:** a 16 KB L2 holds almost all of CoreMark's working set: 585 misses, against 582 compulsory misses. 4 KB L1s alone beat 2 KB L1s plus a 16 KB L2 at 20-cycle memory and trail them by 0.003 CPI at 40 cycles, with 8 KB of SRAM instead of 20 KB.
- **At an 8 KB L2**, Hawkeye has 10–15% fewer misses than LRU behind 2–4 KB L1s, but 12% more behind 1 KB L1s. SHiP is up to 64% worse, because the PC it sees at L2 is mostly a different fetch address for every code line.

## gcc trace sweep

![AMAT vs L1 size](../results/cache_sweep_amat.png)

`results/sweep_results.csv` sweeps L1 size (8–512 KB) and associativity (1–16 ways) on `traces/gcc.trace` (516K accesses), with the default 512 KB L2 behind it. AMAT stays between 11.49 and 11.74 cycles, so L1 geometry barely matters on this trace. Sweeps made before commit `5cf5347` showed much larger differences, because a bug filled only L1 on a miss.
