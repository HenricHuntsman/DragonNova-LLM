#!/usr/bin/env bash
# Level 7 — COMPLETE single transformer layer on SM120, differential vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"
for k in layers f32mat mlp gqa vadd; do
  [ -f "$k.cubin" ] || "$PTXAS" -arch=sm_120 "$k.ptx" -o "$k.cubin"
done
gcc -O2 -I"$TRITON_INC" layer_host.c -o layer_host -lcuda -lm
./layer_host layers.cubin f32mat.cubin mlp.cubin gqa.cubin vadd.cubin