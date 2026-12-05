#!/usr/bin/env bash
# Level 7 — elementwise residual add on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"
"$PTXAS" -arch=sm_120 vadd.ptx -o vadd.cubin
gcc -O2 -I"$TRITON_INC" vadd_host.c -o vadd_host -lcuda -lm
./vadd_host vadd.cubin