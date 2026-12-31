#!/usr/bin/env bash
set -e

SIM="./csim"
if [ ! -f "$SIM" ]; then
    echo "Executable $SIM not found. Building project..."
    make
fi

echo "=========================================="
echo " Running Cache Simulator Invariant Tests  "
echo "=========================================="

PASSED=0
FAILED=0

for tracefile in tests/*.trace traces/*.trace; do
    if [ ! -f "$tracefile" ]; then continue; fi
    
    printf "Testing %-25s ... " "$tracefile"
    
    # Run simulation with JSON output
    JSON_OUT=$($SIM -j "$tracefile" 2>&1)
    
    # Validate invariants using python3
    RESULT=$(python3 - <<EOF
import sys, json

try:
    data = json.loads('''$JSON_OUT''')
    
    loads = data["total_loads"]
    stores = data["total_stores"]
    load_hits = data["load_hits"]
    load_misses = data["load_misses"]
    store_hits = data["store_hits"]
    store_misses = data["store_misses"]
    hit_rate = data["hit_rate"]
    miss_rate = data["miss_rate"]
    
    # Invariant 1: total ops balance
    if (loads + stores) != (load_hits + load_misses + store_hits + store_misses):
        print("FAIL: Operation count mismatch")
        sys.exit(1)
        
    # Invariant 2: hit_rate + miss_rate == 1.0
    if abs((hit_rate + miss_rate) - 1.0) > 0.001:
        print(f"FAIL: Rate sum error ({hit_rate} + {miss_rate})")
        sys.exit(1)
        
    # Invariant 3: loads hit + miss balance
    if loads != (load_hits + load_misses):
        print("FAIL: Load hit/miss mismatch")
        sys.exit(1)
        
    # Invariant 4: stores hit + miss balance
    if stores != (store_hits + store_misses):
        print("FAIL: Store hit/miss mismatch")
        sys.exit(1)
        
    print("PASS")
    sys.exit(0)
except Exception as e:
    print(f"FAIL: Exception ({e})")
    sys.exit(1)
EOF
    )
    
    if [ "$RESULT" = "PASS" ]; then
        echo -e "\033[32m[PASS]\033[0m"
        PASSED=$((PASSED + 1))
    else
        echo -e "\033[31m[FAIL]\033[0m -> $RESULT"
        FAILED=$((FAILED + 1))
    fi
done

printf "Testing %-25s ... " "lru_tie (exact LRU)"
if $SIM -j -c tests/lru_tie.toml tests/lru_tie.trace | grep -q '"load_hits": 2,'; then
    echo -e "\033[32m[PASS]\033[0m"; PASSED=$((PASSED + 1))
else
    echo -e "\033[31m[FAIL]\033[0m -> expected 2 hits for A B A C A in a 2-way set"; FAILED=$((FAILED + 1))
fi

if python3 tests/policy_tests.py; then PASSED=$((PASSED + 1)); else FAILED=$((FAILED + 1)); fi

echo "------------------------------------------"
echo "Test Summary: $PASSED Passed, $FAILED Failed"
if [ "$FAILED" -ne 0 ]; then
    exit 1
fi
