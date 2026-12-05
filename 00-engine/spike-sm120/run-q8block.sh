#!/usr/bin/env bash
# Level 7 — true Q8_0 block-scale matmul on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"

echo "== [1/3] PTX -> cubin (sm_120) =="
"$PTXAS" -arch=sm_120 q8block.ptx -o q8block.cubin
ls -l q8block.cubin

echo "== [2/3] build host verifier =="
gcc -O2 -I"$TRITON_INC" q8block_host.c -o q8block_host -lcuda -lm

echo "== [3/3] run on GPU + compare to CPU =="
./q8block_host q8block.cubin

echo "== SASS =="
"$TRITON_BIN/cuobjdump" -sass q8block.cubin | sed -n '1,40p'