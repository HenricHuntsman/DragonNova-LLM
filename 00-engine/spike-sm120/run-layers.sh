#!/usr/bin/env bash
# Level 7 — RMSNorm + argmax kernels on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
echo "== PTX -> cubin (sm_120) =="
"$PTXAS" -arch=sm_120 layers.ptx -o layers.cubin
gcc -O2 -I"$TRITON_INC" layers_host.c -o layers_host -lcuda -lm
echo "== run =="
./layers_host layers.cubin