#!/usr/bin/env bash
# Level 7 — RMSNorm + argmax kernels on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"
echo "== PTX -> cubin (sm_120) =="
"$PTXAS" -arch=sm_120 layers.ptx -o layers.cubin
gcc -O2 -I"$TRITON_INC" layers_host.c -o layers_host -lcuda -lm
echo "== run =="
./layers_host layers.cubin