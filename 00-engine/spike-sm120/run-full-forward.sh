#!/usr/bin/env bash
# Level 7 — FULL 28-layer Qwen3-0.6B forward (one token) on SM120.
set -euo pipefail
cd "$(dirname "$0")"
TRITON_BIN="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/bin"
TRITON_INC="/home/lisa2029/DragonHub/DragonBridge/.venv-cuda/lib/python3.14/site-packages/triton/backends/nvidia/include"
PTXAS="$TRITON_BIN/ptxas-blackwell"
MODEL="${MODEL:-/home/lisa2029/DragonNova-LLM/models/qwen3-0.6b-q8_0.asmbin}"
TOKEN="${TOKEN:-0}"
for k in layers f32mat mlp gqa vadd; do
  [ -f "$k.cubin" ] || "$PTXAS" -arch=sm_120 "$k.ptx" -o "$k.cubin"
done
gcc -O2 -D_FILE_OFFSET_BITS=64 -I"$TRITON_INC" full_forward_host.c -o full_forward_host -lcuda -lm
./full_forward_host "$MODEL" layers.cubin f32mat.cubin mlp.cubin gqa.cubin vadd.cubin "$TOKEN"