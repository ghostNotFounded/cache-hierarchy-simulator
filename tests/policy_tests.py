#!/usr/bin/env python3
import glob
import json
import os
import subprocess
import sys
import tempfile

SIM = "./csim"
POLICIES = ["lru", "fifo", "srrip", "ship", "hawkeye", "opt"]


def run(trace_lines_or_path, sets, ways, block, policy):
    with tempfile.TemporaryDirectory() as d:
        cfg = os.path.join(d, "c.toml")
        open(cfg, "w").write(
            f'address_bits = 32\n[L1]\nlevel = "L1"\ncycles = 1\nsets_in_cache = {sets}\n'
            f'blocks_per_set = {ways}\nbytes_per_block = {block}\nwrite_allocate = true\n'
            f'write_through = false\neviction = "{policy}"\n')
        trace = trace_lines_or_path
        if isinstance(trace, list):
            trace = os.path.join(d, "t.trace")
            open(trace, "w").write("\n".join(trace_lines_or_path) + "\n")
        out = subprocess.run([SIM, "-j", "-c", cfg, trace], capture_output=True, text=True, check=True)
        r = json.loads(out.stdout)
        return r["load_hits"] + r["store_hits"], r["load_misses"] + r["store_misses"]


failures = []


def check(name, ok, detail=""):
    print(f"Testing {name:<40} ... " + ("\033[32m[PASS]\033[0m" if ok else f"\033[31m[FAIL]\033[0m -> {detail}"))
    if not ok:
        failures.append(name)


seq = lambda *blocks: [f"l 0x{b * 16:x} 1 0x0" for b in blocks]

hits = {p: run(seq(0, 1, 2, 0, 1), 1, 2, 16, p)[0] for p in ("lru", "opt")}
check("opt beats lru on A B C A B (2-way)", hits == {"lru": 0, "opt": 1}, hits)

hits = {p: run(seq(0, 0, 1, 2, 0), 1, 2, 16, p)[0] for p in ("lru", "srrip")}
check("srrip keeps reused line on A A B C A", hits == {"lru": 1, "srrip": 2}, hits)

def scan_trace(ws, scan_len, iters=300):
    t = []
    for i in range(iters):
        t += [f"l 0x{b * 16:x} 1 0x100" for b in range(ws)]
        t += [f"l 0x{(10000 + scan_len * i + k) * 16:x} 1 0x200" for k in range(scan_len)]
    return t


hits = {p: run(scan_trace(6, 4), 1, 8, 16, p)[0] for p in ("lru", "ship", "hawkeye", "opt")}
check("ship/hawkeye protect working set (8-way)",
      hits["lru"] == 0 and min(hits["ship"], hits["hawkeye"]) > 0.98 * hits["opt"], hits)

hits = {p: run(scan_trace(3, 2), 1, 4, 16, p)[0] for p in ("ship", "hawkeye", "opt")}
check("hawkeye protects working set (4-way)", hits["hawkeye"] > 0.98 * hits["opt"], hits)

def run_cfg(cfg_text, lines):
    with tempfile.TemporaryDirectory() as d:
        cfg, trace = os.path.join(d, "c.toml"), os.path.join(d, "t.trace")
        open(cfg, "w").write(cfg_text)
        open(trace, "w").write("\n".join(lines) + "\n")
        out = subprocess.run([SIM, "-j", "-c", cfg, trace], capture_output=True, text=True, check=True)
        return {l["level"]: (l["hits"], l["misses"]) for l in json.loads(out.stdout)["levels"]}


level = lambda name, sets, ways: (f'[{name}]\nlevel = "{name}"\ncycles = 1\nsets_in_cache = {sets}\n'
                                  f'blocks_per_set = {ways}\nbytes_per_block = 16\nwrite_allocate = true\n'
                                  f'write_through = false\neviction = "lru"\n')

lv = run_cfg("address_bits = 32\n" + level("L1", 1, 1) + level("L2", 16, 4), seq(0, 1, 0, 1))
check("clean L1 victims hit in L2", lv == {"L1": (0, 4), "L2": (2, 2)}, lv)

lv = run_cfg("address_bits = 32\n" + level("L1I", 1, 1) + level("L1", 1, 1),
             ["i 0x0 1", "l 0x10 1", "i 0x0 1", "l 0x10 1"])
check("split L1I/L1D do not conflict", lv == {"L1I": (1, 1), "L1": (1, 1)}, lv)

for trace in sorted(glob.glob("tests/*.trace") + glob.glob("traces/*.trace")):
    for sets, ways, block in [(1, 2, 16), (16, 4, 32), (64, 8, 64)]:
        misses = {p: run(trace, sets, ways, block, p)[1] for p in POLICIES}
        worse = [p for p in POLICIES if misses[p] < misses["opt"]]
        check(f"opt <= all: {os.path.basename(trace)} {sets}x{ways}x{block}", not worse, misses)

print(f"Policy tests: {len(failures)} failed")
sys.exit(1 if failures else 0)
