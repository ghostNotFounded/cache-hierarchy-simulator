# Cache Hierarchy Simulator

A C++20 multi-level cache hierarchy simulator configured via TOML and driven by memory address traces.

## Key Features

- **Multi-Level Hierarchy Architecture**: Configurable $L1 \to L2 \to L3$ hierarchy parsed dynamically from TOML.
- **Trace-Driven Simulation**: Evaluates memory operation traces (Reads/Writes) with inter-instruction cycle tracking.
- **Parametric Cache Geometry**: Configurable associativity (direct-mapped to $N$-way), set counts, block size (64B standard), and address bit widths.
- **Flexible Write & Eviction Policies**: Full support for LRU and FIFO eviction policies, Write-Back vs. Write-Through memory updates, and Write-Allocate vs. No-Write-Allocate miss handling.
- **Automated Testing Suite**: Built-in invariant verification test runner executed via `make test`.
- **Parameter Sweeping & Visualization**: Python benchmarking script (`sweep.py`) for sweeping cache parameters, exporting CSV metrics, and plotting performance curves.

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

Example:
```text
L 0x10004 0
S 0x10008 2
```

## Output Metrics

The simulator reports:
- Total Loads & Stores
- Load & Store Hit/Miss Breakdown
- Overall Hit Rate & Miss Rate
- Total Execution Cycles & AMAT (Average Memory Access Time)
