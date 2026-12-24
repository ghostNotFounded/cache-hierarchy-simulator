# Cache Hierarchy Simulator

A C++20 multi-level cache hierarchy simulator configured via TOML and driven by memory address traces.

## Key Features

- **Multi-Level Hierarchy Architecture**: Configurable $L1 \to L2 \to L3$ hierarchy parsed dynamically from TOML. An optional `[L1I]` section adds a separate instruction L1 that shares the lower levels. The hierarchy is non-inclusive: a memory miss fills every level, and dirty evictions write back to the next level.
- **Trace-Driven Simulation**: Evaluates memory operation traces (Reads/Writes) with inter-instruction cycle tracking.
- **Parametric Cache Geometry**: Configurable associativity (direct-mapped to $N$-way), set counts, block size (64B standard), and address bit widths.
- **Flexible Write & Eviction Policies**: LRU, FIFO, SRRIP, SHiP-PC, Hawkeye and Belady's OPT replacement; Write-Back vs. Write-Through memory updates; Write-Allocate vs. No-Write-Allocate miss handling.
- **Automated Testing Suite**: `make test` checks invariants on every trace, exact hit counts for LRU, OPT and SRRIP, scan resistance for SHiP and Hawkeye, and that OPT never misses more than any other policy.
- **Parameter Sweeping & Visualization**: Python benchmarking script (`sweep.py`) for sweeping cache parameters, exporting CSV metrics, and plotting performance curves.

## Results

### CoreMark on an RV32IM core

The simulator was used to size the caches of a [5-stage RV32IM core](https://github.com/ghostNotFounded/RISC-V), driven by instruction and data traces dumped from CoreMark running on the RTL in Verilator (1.3M and 9.4M accesses). The full study is in that repo's README.

| I + D L1s, 2-way, 32 B lines, 20-cycle memory | Workload | LRU | SRRIP | SHiP | Hawkeye | OPT |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| 1 KB + 1 KB | CoreMark 6K | 2.037 | 2.008 | 1.988 | **1.961** | 1.806 |
| 2 KB + 2 KB | CoreMark 6K | 1.428 | 1.427 | 1.426 | **1.422** | 1.412 |
| 4 KB + 4 KB | CoreMark 6K | 1.373 | 1.373 | 1.373 | **1.372** | 1.368 |

Values are total CPI.

- **Capacity matters more than policy.** At 2 KB the best policy (Hawkeye) removes 9% of misses, while doubling to 4 KB with LRU removes 75%.
- **Hawkeye closes up to 52% of the LRU-to-OPT miss gap** on small 2-way caches. At the 4 KB design point every policy is within 0.01 CPI of LRU.
- **L2:** a 16 KB L2 holds CoreMark's whole working set. 4 KB L1s alone match 2 KB L1s plus a 16 KB L2 within 0.7% CPI, using 8 KB instead of 20 KB of SRAM.
- **At an 8 KB L2**, Hawkeye has 10-15% fewer misses than LRU, while SHiP is up to 64% worse because fetch PCs give it nothing to learn from.

### gcc trace sweep

`sweep_results.csv` sweeps L1 size (8-512 KB) and associativity (1-16 way) on `tests/gcc.trace` (516K accesses) with the default 512 KB L2. With the L2 behind it, AMAT stays between 11.57 and 11.74 cycles, so L1 geometry barely matters on this trace. Sweeps made before commit `5cf5347` showed much larger differences, because a bug filled only L1 on a miss.

## Prerequisites

- C++20 compatible compiler (`g++` or `clang++`)
- `make`
- Python 3 (for test runner and parameter sweeper)

## Building & Testing

Compile the executable:

```bash
make
```

Run the automated invariant test suite:

```bash
make test
```

Clean build artifacts:

```bash
make clean
```

## CLI Usage

```bash
./csim [options] <trace_file.trace>
```

### Options:

| Flag | Long Flag | Description |
| :--- | :--- | :--- |
| `-c` | `--config <path>` | Specify custom TOML configuration path (default: `config.toml`) |
| `-j` | `--json` | Output performance statistics in JSON format |
| `-h` | `--help` | Display usage instructions |

### Examples

Default text output:
```bash
./csim tests/smoke.trace
```

JSON formatted output:
```bash
./csim -j -c config.toml tests/smoke.trace
```

## Configuration (`config.toml`)

Define global address width and cache hierarchy levels (`[L1]`, `[L2]`, ...):

```toml
address_bits = 32

[L1]
level           = "L1"
cycles          = 1
sets_in_cache   = 64
blocks_per_set  = 8
bytes_per_block = 64
write_allocate  = true
write_through   = false
eviction        = "LRU"

[L2]
level           = "L2"
cycles          = 4
sets_in_cache   = 1024
blocks_per_set  = 8
bytes_per_block = 64
write_allocate  = true
write_through   = false
eviction        = "LRU"
```

## Parameter Sweeping (`sweep.py`)

Run parameter sweeps over L1 cache sizes (8 KB to 512 KB) and associativity configurations (1-way to 16-way):

```bash
./sweep.py tests/smoke.trace
```

This exports `sweep_results.csv` and prints a formatted ASCII matrix of Hit Rates, AMAT, and Total Cycles.

## Trace File Format

Trace lines consist of:
`<operation> <hex_address> <instructions_since_last_access>`

- `L` / `l`: Load (Read)
- `S` / `s`: Store (Write)
- `I` / `i`: Instruction fetch. It goes to `[L1I]` when that section is configured, otherwise to `[L1]`, and is counted as a load

An optional fourth field gives the hex PC of the instruction making the access. SHiP and Hawkeye use it as their predictor signature. When it's missing, the PC is 0 and those two policies can't tell instructions apart.

Example:
```text
L 0x10004 0
S 0x10008 2 0x400120
```

## Replacement Policies

Set `eviction` in a level's config to one of:

| Policy | Notes |
| :--- | :--- |
| `lru` | True LRU. Every access advances time by at least one, so ties never occur |
| `fifo` | Evicts the line that was inserted first |
| `srrip` | 2-bit RRIP: insert at RRPV 2, reset to 0 on a hit, evict at 3 |
| `ship` | SHiP-PC on top of SRRIP: a table of 16K 3-bit counters indexed by a hash of the PC. Lines are inserted at RRPV 3 when their PC's counter is 0 |
| `hawkeye` | OPTgen (history of 8× associativity) on up to 64 sampled sets trains an 8K-entry PC predictor. Lines predicted cache-averse are inserted at RRPV 7 |
| `opt` | Belady's optimal policy (no bypass). It looks ahead in the trace, so it's only supported at L1 |

With low associativity, SHiP can get stuck. Its counters only go up on a hit, so once a PC's counter reaches 0, its lines are inserted at "evict next", rarely hit, and the counter stays at 0. `tests/policy_tests.py` includes a 4-way case where this happens and Hawkeye doesn't.

## Output Metrics

The simulator reports:
- Hits and misses for each level (`levels` in the JSON output). A level's accesses are the misses of the level above it
- Total Loads & Stores
- Load & Store Hit/Miss Breakdown
- Overall Hit Rate & Miss Rate
- Total Execution Cycles & AMAT (Average Memory Access Time)
