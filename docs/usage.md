# Usage reference

## CLI

```bash
./csim [options] <trace_file.trace>
```

| Flag | Long flag | Description |
| :--- | :--- | :--- |
| `-c` | `--config <path>` | TOML configuration file (default: `config.toml`) |
| `-j` | `--json` | Print statistics as JSON |
| `-h` | `--help` | Show usage |

The trace path must end in `.trace`; otherwise csim prints usage and exits with status 1.

```bash
./csim tests/smoke.trace                       # text output
./csim -j -c config.toml traces/gcc.trace      # JSON output
```

## Configuration

`address_bits` sets the address width. Levels are `[L1]`, `[L2]`, ... and must be numbered contiguously. An optional `[L1I]` adds a separate instruction L1 that shares the lower levels.

```toml
address_bits = 32

[L1I]
level           = "L1I"
cycles          = 1
sets_in_cache   = 64
blocks_per_set  = 2
bytes_per_block = 32
write_allocate  = true
write_through   = false
eviction        = "lru"

[L1]
level           = "L1"
cycles          = 1
sets_in_cache   = 64
blocks_per_set  = 8
bytes_per_block = 64
write_allocate  = true
write_through   = false
eviction        = "lru"

[L2]
level           = "L2"
cycles          = 4
sets_in_cache   = 1024
blocks_per_set  = 8
bytes_per_block = 64
write_allocate  = true
write_through   = false
eviction        = "lru"
```

- `eviction`, `sets_in_cache`, `blocks_per_set` and `bytes_per_block` are required. Sizes must be powers of two, and blocks must be at least 4 bytes.
- `cycles` defaults to 1, `write_allocate` to true, and `write_through` to **true**.
- On a write miss at every level, only the first level's `write_allocate` and `write_through` settings apply.

## Hierarchy and cycle model

- The hierarchy is non-inclusive. A miss at every level fetches the block from memory and fills it into every level. A hit at a lower level fills the levels above it.
- A dirty eviction is written back to the next level, or to memory from the last level.
- Each level probed adds its `cycles`.
- A memory block transfer, whether a fill, a dirty writeback or a write-through, costs 100 cycles per 4-byte word. This is `processorCyclesForMM` in `include/globals.hpp` and is not configurable.
- Filling a block into a cache level costs nothing.
- `total_cycles` is the sum of memory-access cycles, and AMAT is `total_cycles / accesses`. Neither includes instruction execution time.

## Trace format

```text
<op> <hex_address> <instructions_since_last_access> [hex_pc]
```

- `l` / `L` is a load.
- `s` / `S` is a store.
- `i` / `I` is an instruction fetch. It goes to `[L1I]` when that level is configured, otherwise to `[L1]`, and counts as a load.

The third field is parsed but not used by the cycle model. The optional PC is the predictor signature for SHiP and Hawkeye. When it's missing, the PC is 0 and those two policies can't tell instructions apart.

```text
L 0x10004 0
S 0x10008 2 0x400120
```

## Replacement policies

Set `eviction` to one of:

| Policy | Notes |
| :--- | :--- |
| `lru` | True LRU. A global clock advances once per access, so ties never happen |
| `fifo` | Evicts the line that was inserted first |
| `srrip` | 2-bit RRIP: insert at RRPV 2, reset to 0 on a hit, evict at 3 |
| `ship` | SHiP-PC on top of SRRIP: 16K 3-bit counters indexed by a hash of the PC. Lines whose PC counter is 0 are inserted at RRPV 3 |
| `hawkeye` | OPTgen (history of 8× associativity) on up to 64 sampled sets trains an 8K-entry PC predictor. Lines predicted cache-averse are inserted at RRPV 7 |
| `opt` | Belady's optimal policy (no bypass). It looks ahead in the trace, so it's only supported at L1 |

At low associativity SHiP can get stuck. Its counters only go up on a hit, so once a PC's counter reaches 0, its lines are inserted at "evict next", rarely hit, and the counter stays at 0. `tests/policy_tests.py` has a 4-way case where this happens and Hawkeye doesn't.

## Output

- Hits and misses for each level (`levels` in the JSON). L2's accesses are the misses from L1 and L1I. Writebacks into a level are not counted as accesses.
- Total loads and stores, and hits and misses for each.
- Hierarchy hit rate and miss rate. A hit at any level counts as a hit.
- `total_cycles` and AMAT, as described in the cycle model above.

## Parameter sweep

```bash
python3 scripts/sweep.py traces/gcc.trace      # run from the repo root
```

This sweeps L1 size (8–512 KB) and associativity (1–16 ways) with the default L2 and prints a table. It also rewrites `results/sweep_results.csv` (`--csv` changes the path), plus `results/cache_sweep_hit_rate.png` and `results/cache_sweep_amat.png` if matplotlib is installed.
