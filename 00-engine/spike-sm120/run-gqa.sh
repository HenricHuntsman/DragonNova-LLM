#!/usr/bin/env bash
# Level 7 — grouped-query attention on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
"$PTXAS" -arch=sm_120 gqa.ptx -o gqa.cubin
gcc -O2 -I"$TRITON_INC" gqa_host.c -o gqa_host -lcuda -lm
./gqa_host gqa.cubin