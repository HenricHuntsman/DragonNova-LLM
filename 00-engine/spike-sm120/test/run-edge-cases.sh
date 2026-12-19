#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source ./toolchain.sh
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for kernel in smoke matmul_q8 attn; do
    "$PTXAS" -arch=sm_120 "$kernel.ptx" -o "$work/$kernel.cubin"
done
"${CC:-gcc}" -O2 -I"$TRITON_INC" test/edge_cases.c -o "$work/edge" -lcuda -lm
(cd "$work" && ./edge)
