#!/usr/bin/env bash
# Build & run every SM120 kernel test, then the full 28-layer forward.
set -euo pipefail
cd "$(dirname "$0")"
for s in run.sh run-matmul.sh run-q8block.sh run-layers.sh run-mlp.sh \
         run-attn.sh run-gqa.sh run-f32mat.sh run-vadd.sh run-layer.sh \
         run-real-layer.sh; do
  printf "%-20s " "$s"; ./"$s" >/tmp/dragon_spike_out 2>&1 \
    && grep -oE "PASS|max_rel_err=[0-9.e+-]+|max_abs=[0-9.e+-]+" /tmp/dragon_spike_out | tail -1 \
    || { echo FAIL; exit 1; }
done
echo "-----------------------------------------"
echo "FULL 28-layer forward (real Qwen3-0.6B):"
TOKEN="${TOKEN:-9707}" ./run-full-forward.sh 2>/dev/null | tail -1
echo "-----------------------------------------"
echo "MULTI-TOKEN forward (KV cache + per-pos RoPE + causal):"
TOKS="${TOKS:-9707 1 2 3}" ./run-multi-forward.sh 2>/dev/null | grep -E "pos|FINAL"
echo "-----------------------------------------"
echo "AUTOREGRESSIVE greedy generation (resident weights, KV cache):"
GEN="${GEN:-8}" PROMPT_TOKS="${PROMPT_TOKS:-9707 1 2 3}" ./run-generate.sh 2>/dev/null | grep -E "GENERATED|gen\["
