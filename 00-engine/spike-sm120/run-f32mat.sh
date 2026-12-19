#!/usr/bin/env bash
# Level 7 — general f32 matmul on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
"$PTXAS" -arch=sm_120 f32mat.ptx -o f32mat.cubin
gcc -O2 -I"$TRITON_INC" f32mat_host.c -o f32mat_host -lcuda -lm
./f32mat_host f32mat.cubin