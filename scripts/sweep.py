#!/usr/bin/env python3
"""
Cache Hierarchy Simulator - Parameter Sweeping & Visualization Tool
Sweeps over L1 Cache Sizes and Associativity levels, runs `./csim -j`,
exports results to CSV, prints an ASCII table, and plots graphs using matplotlib.
"""

import argparse
import csv
import json
import os
import subprocess
import sys
import tempfile

def create_config_file(sets, assoc, block_bytes=64, cycles=1):
    content = f"""address_bits = 32

[L1]
level               = "L1"
cycles              = {cycles}
sets_in_cache       = {sets}
blocks_per_set      = {assoc}
bytes_per_block     = {block_bytes}
write_allocate      = true
write_through       = false
eviction            = "LRU"

[L2]
level               = "L2"
cycles              = 4
sets_in_cache       = 1024
blocks_per_set      = 8
bytes_per_block     = {block_bytes}
write_allocate      = true
write_through       = false
eviction            = "LRU"
"""
    return content

def run_sweep(trace_file, executable="./csim"):
    if not os.path.exists(executable):
        subprocess.run(["make"], check=True)

    block_bytes = 64
    assoc_list = [1, 2, 4, 8, 16]
    size_kb_list = [8, 16, 32, 64, 128, 256, 512]

    results = []

    print(f"Running sweep on trace '{trace_file}'...")
    print("-" * 75)
    print(f"{'Cache Size':<12} | {'Assoc':<8} | {'Sets':<8} | {'Hit Rate':<10} | {'AMAT':<10} | {'Total Cycles':<12}")
    print("-" * 75)

    for size_kb in size_kb_list:
        total_bytes = size_kb * 1024
        for assoc in assoc_list:
            sets = total_bytes // (assoc * block_bytes)
            if sets < 1:
                continue

            config_str = create_config_file(sets=sets, assoc=assoc, block_bytes=block_bytes)

            with tempfile.NamedTemporaryFile("w", suffix=".toml", delete=False) as tmp:
                tmp.write(config_str)
                tmp_path = tmp.name

            try:
                cmd = [executable, "-j", "-c", tmp_path, trace_file]
                res = subprocess.run(cmd, capture_output=True, text=True, check=True)
                data = json.loads(res.stdout)

                hit_rate = data["hit_rate"]
                amat = data["amat"]
                cycles = data["total_cycles"]

                results.append({
                    "size_kb": size_kb,
                    "assoc": assoc,
                    "sets": sets,
                    "hit_rate": hit_rate,
                    "amat": amat,
                    "cycles": cycles
                })

                print(f"{size_kb:<10} KB | {assoc:<8} | {sets:<8} | {hit_rate:<10.6f} | {amat:<10.2f} | {cycles:<12}")

            finally:
                if os.path.exists(tmp_path):
                    os.remove(tmp_path)

    print("-" * 75)
    return results

def export_csv(results, filename="results/sweep_results.csv"):
    with open(filename, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=["size_kb", "assoc", "sets", "hit_rate", "amat", "cycles"])
        writer.writeheader()
        writer.writerows(results)
    print(f"Results exported to '{filename}'.")

def generate_plots(results):
    try:
        import matplotlib.pyplot as plt
    except ImportError:
        print("\n[Note] 'matplotlib' module not found. Skipping plot generation.")
        print("To generate graphs, install matplotlib via: pip install matplotlib")
        return

    # Group by associativity
    assoc_groups = {}
    for r in results:
        assoc = r["assoc"]
        if assoc not in assoc_groups:
            assoc_groups[assoc] = {"size_kb": [], "hit_rate": [], "amat": []}
        assoc_groups[assoc]["size_kb"].append(r["size_kb"])
        assoc_groups[assoc]["hit_rate"].append(r["hit_rate"])
        assoc_groups[assoc]["amat"].append(r["amat"])

    # Figure 1: Hit Rate vs Cache Size
    plt.figure(figsize=(10, 6))
    for assoc, data in sorted(assoc_groups.items()):
        label = "Direct Mapped" if assoc == 1 else f"{assoc}-Way"
        plt.plot(data["size_kb"], [h * 100 for h in data["hit_rate"]], marker='o', label=label)

    plt.xlabel("L1 Cache Size (KB)")
    plt.ylabel("Hit Rate (%)")
    plt.title("L1 Cache Size vs. Hit Rate Across Associativity Levels")
    plt.xscale('log', base=2)
    plt.xticks(sorted(list(set(r["size_kb"] for r in results))), [f"{s}K" for s in sorted(list(set(r["size_kb"] for r in results)))])
    plt.grid(True, which="both", ls="--", alpha=0.5)
    plt.legend()
    plt.tight_layout()
    plt.savefig("results/cache_sweep_hit_rate.png", dpi=300)
    print("Saved plot to 'results/cache_sweep_hit_rate.png'.")

    # Figure 2: AMAT vs Cache Size
    plt.figure(figsize=(10, 6))
    for assoc, data in sorted(assoc_groups.items()):
        label = "Direct Mapped" if assoc == 1 else f"{assoc}-Way"
        plt.plot(data["size_kb"], data["amat"], marker='s', label=label)

    plt.xlabel("L1 Cache Size (KB)")
    plt.ylabel("Average Memory Access Time (AMAT Cycles)")
    plt.title("L1 Cache Size vs. AMAT Across Associativity Levels")
    plt.xscale('log', base=2)
    plt.xticks(sorted(list(set(r["size_kb"] for r in results))), [f"{s}K" for s in sorted(list(set(r["size_kb"] for r in results)))])
    plt.grid(True, which="both", ls="--", alpha=0.5)
    plt.legend()
    plt.tight_layout()
    plt.savefig("results/cache_sweep_amat.png", dpi=300)
    print("Saved plot to 'results/cache_sweep_amat.png'.")

def main():
    parser = argparse.ArgumentParser(description="Cache Hierarchy Parameter Sweeper")
    parser.add_argument("trace", nargs="?", default="tests/smoke.trace", help="Trace file to run (default: tests/smoke.trace)")
    parser.add_argument("--csv", default="results/sweep_results.csv", help="CSV output filename")
    args = parser.parse_args()

    results = run_sweep(args.trace)
    export_csv(results, args.csv)
    generate_plots(results)

if __name__ == "__main__":
    main()
