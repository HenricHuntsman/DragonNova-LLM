# Module: Linux CLI (`dragonnova` command)

The user-facing interface for CPU inference, training diagnostics, and model management.

## Install
```bash
make install                       # -> /usr/local (dragonnova, asm-llm, man page, models)
make install PREFIX=/opt/dn        # custom prefix
make install DESTDIR=/tmp/stage    # staging for packaging
```

## Commands

### `dragonnova run` — single inference
```bash
dragonnova run --raw -p "What is 2+2?" -n 32 -t 2
# Output: "2 + 2 = 4"
```

Options:
- `-p, --prompt TEXT` — input prompt (default: "The capital of France is")
- `-n, --tokens N` — max tokens to generate (default: 64)
- `-t, --threads N` — CPU threads (default: auto-detect)
- `--raw` — disable template wrapping (use as-is)
- `-m, --model PATH` — `.asmbin` model (default: ~/.local/share/dragonnova/*)

### `dragonnova chat` — multi-turn interactive
```bash
dragonnova chat -t 4
# Output: interactive REPL, Ctrl-D to exit
```

Options:
- `-t, --threads N` — CPU threads
- `--model PATH` — override model
- `--ctx N` — context window (default: 4096)

### `dragonnova bench` — performance testing
```bash
dragonnova bench
# Output: throughput (tok/s) across 1, 2, 4, 6, 8, 12 threads
```

### `dragonnova doctor` — system check
```bash
dragonnova doctor
# Output: CPU (AVX2 ✅), model (cached ✅), toolchain (nasm ✅), etc.
```

### `dragonnova models` — model management
```bash
dragonnova models list              # show cached models
dragonnova models fetch qwen3-0.6b  # download (or export from local HF)
dragonnova models remove qwen3-0.6b # delete cached model
```

### `dragonnova version`
```bash
dragonnova version
# Output: v2.0.0 (DragonNova-LLM)
```

---

## Configuration

**Config file**: `~/.config/dragonnova/config`

```ini
[inference]
model = qwen3-0.6b-q8_0
threads = 4
ctx = 4096
prompt_template = chatml  # or raw

[performance]
prefill_batch = 32
kv_cache_tokens = 2048

[advanced]
fast_q8 = 1
avx1 = 0
```

**Environment variables** (override config file):
```bash
export DRAGONNOVA_MODEL=models/qwen3-0.6b-q8_0.asmbin
export DRAGONNOVA_THREADS=4
export DRAGONNOVA_CTX=4096
dragonnova run -p "test" -n 16
```

---

## Model files

**Location**: `~/.local/share/dragonnova/`

**Format**: `.asmbin` v1/v2 (binary model container)
- Header (128 bytes): magic, dimensions, offsets, format flags
- Tokenizer (BPE merges table)
- Weights (quantized to Q8_0 or Q4_K)
- KV cache (allocated at runtime)

**Supported models**:
- Qwen3-0.6B Q8_0 (613 MiB) ✅
- Qwen3-0.6B Q4_K (192 MiB) ✅
- Qwen3-4B Q4_K (~600 MiB, requires ≥ 8 GB RAM) — testing
- Any HuggingFace model (via export script)

---

## Troubleshooting

| Issue | Solution |
|---|---|
| `CPUID check failed: AVX2 not available` | Requires Intel/AMD CPU with AVX2+FMA (Haswell+/Piledriver+) |
| `Model not found` | Run `dragonnova models fetch qwen3-0.6b` or check `~/.local/share/dragonnova/` |
| `Slow inference (< 10 tok/s on 4 threads)` | Reduce `threads`, check CPU governor (`cpufreq-set`), verify no background workload |
| `OOM during generation` | Reduce `ctx` (context window), use Q4_K instead of Q8_0 |

---

## Man page
```bash
man dragonnova
# Full reference
```

---

## Uninstall
```bash
make uninstall          # remove /usr/local/bin/dragonnova, man page, library
# Models in ~/.local/share/dragonnova/ persist (user-owned)
```
