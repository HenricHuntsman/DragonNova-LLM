# Module: CPU inference (`shared/` + `01-qwen3-inference/`)

The only part that runs on our machine. Pure x86-64 NASM, zero libc.

## Build
`make all` (or `./build.sh`) → `build/asm-llm`.

## Files & jobs
| File | Job |
|---|---|
| `01-qwen3-inference/main.asm` | `_start`, CPUID gate, arg parse, run/chat loop, sampling |
| `shared/transformer.asm` | `model_init`, `transformer_forward`, `transformer_prefill`, KV cache |
| `shared/matmul.asm` | Q8_0 / Q4_0 / Q4_K matmul (AVX2+FMA) |
| `shared/tokenizer.asm` | BPE encode/decode, ChatML prompt |
| `shared/pretok.asm` | Qwen pre-tokenizer |
| `shared/math.asm` | RMSNorm, softmax, SiLU, RoPE, argmax, top-p |
| `shared/threads.asm` | thread pool (raw clone+futex), row/head split |
| `shared/syscalls.asm` | open/mmap/read/write/clock/exit |
| `shared/constants.inc` | `.asmbin` header + CTX offsets |
| `shared/isa.inc` | AVX1/AVX2 build flags |

## The one loop to understand
```
_start → model_init → tp_init → tok_build_chat_prompt
  → transformer_prefill(prompt)        # batched, fast
  → repeat N times:
        transformer_forward(last token) # one token, uses KV cache
        pick_next_token(logits)         # argmax or top-p
        tok_write_stdout(token)
  → tp_shutdown → model_free → sys_exit
```

## Measured on Ryzen 5 5600XT (Qwen3-0.6B Q8_0, 64 tok)
| threads | tok/s |
|---|---|
| 1 | 41 |
| 4 | 58 (best) |
| 8 | 52 |
| 12 | 50 |

Past 4 threads it's memory-bandwidth bound (dual-channel DDR4).

## Try it
```bash
make dragonnova-run MODEL=models/qwen3-0.6b-q8_0.asmbin THREADS=4 NTOK=64
```