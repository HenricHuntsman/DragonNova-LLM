#!/usr/bin/env bash
# Level 7 — AUTOREGRESSIVE greedy generation on SM120 (resident weights, KV cache).
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
MODEL="${MODEL:-../../models/qwen3-0.6b-q8_0.asmbin}"
GEN="${GEN:-8}"
PROMPT_TOKS="${PROMPT_TOKS:-9707 1 2 3}"
for k in layers f32mat mlp gqa vadd; do
  [ -f "$k.cubin" ] || "$PTXAS" -arch=sm_120 "$k.ptx" -o "$k.cubin"
done
gcc -O2 -D_FILE_OFFSET_BITS=64 -I"$TRITON_INC" gpu_generate_host.c -o gpu_generate_host -lcuda -lm
./gpu_generate_host "$MODEL" layers.cubin f32mat.cubin mlp.cubin gqa.cubin vadd.cubin "$GEN" $PROMPT_TOKS