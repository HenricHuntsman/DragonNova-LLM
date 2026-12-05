#!/usr/bin/env bash
# Level 7 — softmax kernel on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
"$TRITON_BIN/ptxas-blackwell" -arch=sm_120 attn.ptx -o attn.cubin
gcc -O2 -I"$TRITON_INC" attn_host.c -o attn_host -lcuda -lm
./attn_host attn.cubin