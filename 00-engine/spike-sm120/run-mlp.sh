#!/usr/bin/env bash
# Level 7 — RoPE + SwiGLU kernels on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"
"$PTXAS" -arch=sm_120 mlp.ptx -o mlp.cubin
gcc -O2 -I"$TRITON_INC" mlp_host.c -o mlp_host -lcuda -lm
./mlp_host mlp.cubin