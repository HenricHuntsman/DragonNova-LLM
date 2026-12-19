#!/usr/bin/env bash
# Level 7 — MULTI-TOKEN Qwen3-0.6B forward on SM120 (KV cache + per-pos RoPE + causal).
set -euo pipefail
cd "$(dirname "$0")"
source ./toolchain.sh
MODEL="${MODEL:-../../models/qwen3-0.6b-q8_0.asmbin}"
TOKS="${TOKS:-0 1 2}"
for k in layers f32mat mlp gqa vadd; do
  [ -f "$k.cubin" ] || "$PTXAS" -arch=sm_120 "$k.ptx" -o "$k.cubin"
done
gcc -O2 -D_FILE_OFFSET_BITS=64 -I"$TRITON_INC" multi_forward_host.c -o multi_forward_host -lcuda -lm
./multi_forward_host "$MODEL" layers.cubin f32mat.cubin mlp.cubin gqa.cubin vadd.cubin $TOKS