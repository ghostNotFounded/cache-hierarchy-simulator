# Cache Hierarchy Simulator

[![ci](https://github.com/ghostNotFounded/cache-hierarchy-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/ghostNotFounded/cache-hierarchy-simulator/actions/workflows/ci.yml) ![license](https://img.shields.io/badge/license-MIT-blue) ![C++20](https://img.shields.io/badge/C%2B%2B-20-blue)

csim is a trace-driven, multi-level cache simulator written in C++20. Each level's geometry, write policy and replacement policy is set in a TOML file. It supports split L1 instruction and data caches with any number of shared lower levels, and six replacement policies: LRU, FIFO, SRRIP, SHiP-PC, Hawkeye and Belady's OPT.

I used it to size the caches of my [RV32IM pipelined core](https://github.com/ghostNotFounded/RISC-V), using instruction and data traces from CoreMark running on the RTL.

## Results

| I + D L1s, 2-way, 32 B lines | LRU | SRRIP | SHiP | Hawkeye | OPT |
| :--- | :---: | :---: | :---: | :---: | :---: |
| 1 KB + 1 KB | 2.036 | 2.008 | 1.988 | **1.961** | 1.806 |
| 2 KB + 2 KB | 1.428 | 1.427 | 1.426 | **1.422** | 1.412 |
| 4 KB + 4 KB | 1.373 | 1.373 | 1.373 | **1.372** | 1.368 |

The table shows the core's CPI on CoreMark 6K (9.4M accesses) with 20-cycle memory.

- **Capacity beats policy.** At 2 KB, the best policy removes 9% of misses, while doubling to 4 KB with LRU removes 75%.
- **Hawkeye closes up to 52% of the LRU-to-OPT miss gap** on small caches. At the 4 KB design point, no policy is more than 0.01 CPI better than LRU.
- **An L2 isn't worth it for this core.** 4 KB L1s alone beat 2 KB L1s plus a 16 KB L2 at 20-cycle memory, using 8 KB of SRAM instead of 20 KB.

The methodology, the L2 results and a gcc sweep are in [docs/results.md](docs/results.md).

## Quick start

You need a C++20 compiler, `make` and Python 3.

```bash
git clone https://github.com/ghostNotFounded/cache-hierarchy-simulator && cd cache-hierarchy-simulator
make && make test                              # build, then run the invariant and policy tests
./csim -c config.toml traces/gcc.trace         # L1 + L2 on a 516K-access gcc trace
./csim -j -c config.toml traces/gcc.trace      # the same, as JSON
```

A trace has one access per line, `<l|s|i> <hex_addr> <instrs_since_last> [hex_pc]`. The CLI, configuration keys, cycle model and policy details are in [docs/usage.md](docs/usage.md).

## Testing

`make test` checks:
- hit and miss invariants on every trace;
- exact hit counts for LRU, OPT and SRRIP on hand-built traces;
- scan resistance for SHiP and Hawkeye;
- that OPT never misses more than any other policy on the gcc and swim traces.

CI runs it on every push.

## Repository layout

| Path | Contents |
| :--- | :--- |
| `src/`, `include/` | Simulator: hierarchy (`cache.cpp`), replacement policies (`replacement.cpp`), trace reader and CLI |
| `tests/` | Test runner, policy tests and small hand-written traces |
| `traces/` | gcc and swim workload traces |
| `scripts/sweep.py` | L1 size and associativity sweep |
| `results/` | Sweep CSV and plots |
| `docs/` | Usage reference and results |

## License

MIT. `include/toml.hpp` is [toml++](https://github.com/marzer/tomlplusplus) v3.4.0, also MIT-licensed.
