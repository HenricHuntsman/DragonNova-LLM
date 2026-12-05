#!/usr/bin/env bash
# DragonNova-LLM — fetch a small Qwen3 model and export it to .asmbin.
# Usage: scripts/fetch-model.sh [model-id] [out.asmbin]
set -euo pipefail
cd "$(dirname "$0")/.."

MODEL_ID="${1:-Qwen/Qwen3-0.6B}"
OUT="${2:-models/qwen3-0.6b-q8_0.asmbin}"
DIR="models/$(basename "$MODEL_ID" | tr '[:upper:]' '[:lower:]')-bf16"

mkdir -p "$DIR" models
base="https://huggingface.co/$MODEL_ID/resolve/main"
for f in config.json tokenizer.json model.safetensors; do
  if [ ! -s "$DIR/$f" ]; then
    echo "[fetch] $f"
    curl -sL -o "$DIR/$f" "$base/$f?download=true"
  fi
done

echo "[fetch] exporting -> $OUT"
python3 scripts/export_weights.py --model-dir "$DIR" --out "$OUT" --scale-dtype fp16
echo "[fetch] done: $OUT"