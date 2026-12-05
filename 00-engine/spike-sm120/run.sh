#!/usr/bin/env bash
# DragonNova-LLM SM120 spike — compile & run the first native Blackwell kernel.
# Uses the Triton-bundled ptxas-blackwell / nvdisasm (no CUDA toolkit needed)
# and the stock libcuda driver API. Does NOT touch driver/firmware.
set -euo pipefail
cd "$(dirname "$0")"

TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"
NVDIS="$TRITON_BIN/nvdisasm"

echo "== [1/4] PTX -> cubin (sm_120) =="
"$PTXAS" -arch=sm_120 smoke.ptx -o smoke.cubin
ls -l smoke.cubin

echo "== [2/4] build host launcher =="
gcc -O2 -I"$TRITON_INC" smoke_host.c -o smoke_host -lcuda
echo "built smoke_host"

echo "== [3/4] run on GPU =="
./smoke_host smoke.cubin

echo "== [4/4] disassemble cubin (SM120 SASS) =="
# nvdisasm (2025 build) predates SM120 decode; cuobjdump handles sm_120.
"$TRITON_BIN/cuobjdump" -sass smoke.cubin | tee smoke.sass