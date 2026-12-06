#!/usr/bin/env bash
# run-edge-cases.sh — Build and run SM120 edge case tests
set -euo pipefail
cd "$(dirname "$0")"

TRITON_BIN="${TRITON_BIN:-/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin}"
TRITON_INC="${TRITON_INC:-/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include}"
PTX_DIR=".."
OUT_DIR="."

echo "== [1/2] Build edge_cases test =="
gcc -O2 -I"$TRITON_INC" edge_cases.c -o "$OUT_DIR/test_edge_cases" -lcuda -lm
if [ ! -f "$OUT_DIR/test_edge_cases" ]; then
    echo "FAILED: Could not build edge_cases"
    exit 1
fi
echo "Built test_edge_cases"

echo ""
echo "== [2/2] Run edge case tests =="
"$OUT_DIR/test_edge_cases"
exit_code=$?

echo ""
if [ $exit_code -eq 0 ]; then
    echo "✓ Edge case tests PASSED"
else
    echo "✗ Edge case tests FAILED (exit code $exit_code)"
fi

exit $exit_code
