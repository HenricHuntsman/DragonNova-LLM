#!/usr/bin/env bash
# Level 7 — RoPE + SwiGLU kernels on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
"$PTXAS" -arch=sm_120 mlp.ptx -o mlp.cubin
gcc -O2 -I"$TRITON_INC" mlp_host.c -o mlp_host -lcuda -lm
./mlp_host mlp.cubin