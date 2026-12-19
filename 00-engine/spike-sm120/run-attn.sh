#!/usr/bin/env bash
# Level 7 — softmax kernel on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
"$PTXAS" -arch=sm_120 attn.ptx -o attn.cubin
gcc -O2 -I"$TRITON_INC" attn_host.c -o attn_host -lcuda -lm
./attn_host attn.cubin