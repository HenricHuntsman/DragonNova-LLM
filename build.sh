#!/usr/bin/env bash
# DragonNova-LLM build helper — CPU-first.
# Auto-detects nasm; falls back to a userspace copy in /tmp/kilo/nasm-root if present.
set -euo pipefail
cd "$(dirname "$0")"

if ! command -v nasm >/dev/null 2>&1; then
  if [ -x /tmp/kilo/nasm-root/usr/bin/nasm ]; then
    export PATH="/tmp/kilo/nasm-root/usr/bin:$PATH"
    echo "[build.sh] using userspace nasm at /tmp/kilo/nasm-root"
  else
    echo "[build.sh] ERROR: nasm not found. Install with: sudo apt install nasm" >&2
    exit 1
  fi
fi

echo "[build.sh] nasm: $(nasm -v)"
make all
echo "[build.sh] done. Binaries in build/:"
ls -lh build/asm-llm build/asm-llm-os.elf build/asm-gpt-train 2>/dev/null || true