#!/usr/bin/env bash
# Level 6 — Q8_0 int8 matmul on SM120, differential vs CPU reference.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"

echo "== [1/3] PTX -> cubin (sm_120) =="
"$PTXAS" -arch=sm_120 matmul_q8.ptx -o matmul_q8.cubin
ls -l matmul_q8.cubin

echo "== [2/3] build host verifier =="
gcc -O2 -I"$TRITON_INC" matmul_q8_host.c -o matmul_q8_host -lcuda -lm

echo "== [3/3] run on GPU + compare to CPU =="
./matmul_q8_host matmul_q8.cubin

echo "== SASS =="
"$TRITON_BIN/cuobjdump" -sass matmul_q8.cubin | sed -n '1,60p'