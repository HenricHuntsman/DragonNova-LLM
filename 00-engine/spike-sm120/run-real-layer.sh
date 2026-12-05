#!/usr/bin/env bash
# Level 7 — REAL Qwen3-0.6B layer 0 on SM120 (real weights, real dims), vs CPU.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"
MODEL="${MODEL:-/home/lisa2029/DragonNova-LLM/models/qwen3-0.6b-q8_0.asmbin}"
for k in layers f32mat mlp gqa vadd; do
  [ -f "$k.cubin" ] || "$PTXAS" -arch=sm_120 "$k.ptx" -o "$k.cubin"
done
gcc -O2 -D_FILE_OFFSET_BITS=64 -I"$TRITON_INC" real_layer_host.c -o real_layer_host -lcuda -lm
./real_layer_host "$MODEL" layers.cubin f32mat.cubin mlp.cubin gqa.cubin vadd.cubin