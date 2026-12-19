#!/usr/bin/env bash
# Level 7 — elementwise residual add on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
"$PTXAS" -arch=sm_120 vadd.ptx -o vadd.cubin
gcc -O2 -I"$TRITON_INC" vadd_host.c -o vadd_host -lcuda -lm
./vadd_host vadd.cubin