# DragonNova-LLM — Architecture & Coding Field Guide

> A from-scratch teaching guide to how this engine actually works, written for
> someone who knows C but has never read a hand-written x86-64 NASM LLM.
> Every claim cites `file:line` in this repo. Fork of
> [alesha-pro/llm.asm](https://github.com/alesha-pro/llm.asm) (MIT).

---

## 0. The 30-second mental model

A transformer forward pass is mostly **matrix multiplies**. The whole trick of
this project is:

1. Store the model **quantized to int8/int4** so it fits in RAM/VRAM.
2. Write the matmul kernels **by hand in AVX2/FMA assembly** so they stream
   weights from memory at maximum bandwidth.
3. Keep **zero dependencies** — no libc, no malloc, no CUDA. Talk to the OS
   through raw syscalls (Linux) or raw hardware (bare metal).

Everything else (tokenizer, KV cache, sampling, the OS shell) is plumbing
around that core loop.

```
text → [tokenizer] → ids → [transformer forward] → logits → [sample] → id → text
                              ↑
                   Q8_0/Q4 matmul (AVX2) + KV cache
```

---

## 1. Repository map (what lives where)

| Dir | What it is | Runs on our box? |
|---|---|---|
| `shared/` | The CPU engine used by everything: matmul, transformer, tokenizer, math, threads, syscalls | ✅ |
| `01-qwen3-inference/` | Linux CLI `asm-llm` (Phase 1) | ✅ |
| `02-baremetal-os/` | Bootable Multiboot CPU OS with a chat REPL (Phase 2) | ✅ (QEMU) |
| `03-minigpt-train/` | From-scratch GPT trainer + Braille TUI (Phase 3) | ✅ |
| `00-engine/` | **GPU** engine: SASS (upstream SM86/SM89 and separate SM120 port); DragonNova SM120 PTX | ✅ (PTX on RTX 5060 Ti) |
| `04..06` | Hypervisor / eBPF / zero-app OS experiments | research |
| `dragonnova/` | Our config, theme, logo | — |
| `scripts/` | Exporters, ISO builders, tests | — |

The **default CPU build** is `shared/` + `01` + `02` + `03`. `00-engine/` is the
GPU part and is a separate build (`make -C 00-engine`).

---

## 2. The model file format (`.asmbin`)

`scripts/export_weights.py` converts a Hugging Face safetensors checkpoint into a
flat, mmap-able `.asmbin`. Header is 128 bytes (`shared/constants.inc`), magic
`0x4C4D5341` ("SAML"). Key fields: layer count, section offsets
(`off_tokenizer`, `off_embed`, `off_layers`, `off_final_nrm`, `off_lm_head`),
per-layer byte stride, total size.

**Weight layout is per-row split Q8_0** (`shared/matmul.asm:1-40`):
each row of `K` int8 weights is followed by `K/32` fp16 block scales.
`row_stride = K + K/16`. Block size 32, symmetric int8 in `[-127,127]`,
`w = q * d`. Q4_0 packs two 4-bit weights per byte (`stride = K/2 + K/16`);
Q4_K uses 256-weight super-blocks.

Why this layout? The matmul kernel reads a row with **one linear pass** and
already has the scales inline — no separate dequant buffer, perfect for streaming
from DRAM.

---

## 3. CPU inference walkthrough (`01` + `shared`)

### 3.1 Startup & CPU gating — `01-qwen3-inference/main.asm`
- `_start` (`main.asm:53`) is the ELF entry. First thing it does is **CPUID**
  (`main.asm:61-86`): it refuses to run unless the OS enabled AVX2+FMA+F16C
  (checks ECX bits and XCR0). No libc `main`, no stack canary — we set up our own
  stack alignment (`main.asm:56`).
- Arg parsing is a hand-rolled loop over `argv` (`main.asm:108-347`).
- Then `model_init` (`main.asm:355`) mmaps and validates the `.asmbin`,
  `tp_init` (`main.asm:361`) spins up the thread pool.

### 3.2 The thread pool — `shared/threads.asm`
- `tp_init` (`threads.asm:69`) creates up to 64 worker threads with raw
  `clone`/futex (no pthreads). It even reads cgroup v1/v2 CPU quotas
  (`threads.asm:518+`) so it doesn't oversubscribe a container.
- Work is split by **row ranges**: `tp_matmul_q8_0` (`threads.asm:332`) gives
  each thread a contiguous slice of the output rows; `tp_gqa_attn`
  (`threads.asm:471`) splits attention heads.
- This is why on our 6-core chip throughput peaks at ~4 threads: past that the
  workers fight over dual-channel memory bandwidth.

### 3.3 Forward pass — `shared/transformer.asm`
Per token (`transformer_forward`, `transformer.asm:1752`), for each of the 28 layers:
1. **RMSNorm** (`math.asm:545`) → `x`
2. **Q/K/V projections**: matmul (Q8_0) → per-head **QK-Norm** → **RoPE**
   (`math.asm:467`)
3. Write K,V into the **paged KV cache** (32 tokens/block, head-major;
   reserve/trim at `transformer.asm:1550/1607`)
4. **GQA attention** (16 query heads / 8 KV heads) over the cache
   (`transformer.asm:3280`) + softmax (`math.asm:672`)
5. **O-projection** + residual
6. **RMSNorm** → **SwiGLU MLP** (gate/up/down matmuls, SiLU `math.asm:846`) + residual
7. Final RMSNorm → **tied LM head** matmul → logits

**Prefill** (`transformer_prefill`, `transformer.asm:2429`) is the same math but
batched over N prompt tokens (batches of 32) for throughput — that's the 3000+
tok/s number.

### 3.4 Sampling — `main.asm` + `math.asm`
`pick_next_token` (`main.asm:1042`): greedy = `argmax_f32` (`math.asm:1167`);
temperature>0 = `sample_top_p` (`math.asm:1306`). The decode loop is
`run_tokens` (`main.asm:655`): prefill once, then one `transformer_forward` per
token, appending to the KV cache.

### 3.5 Tokenizer — `shared/tokenizer.asm` + `shared/pretok.asm`
Byte-Pair Encoding. `tok_encode_bpe` (`tokenizer.asm:37`) does greedy longest-match
merges using a 2^19-slot open-addressing hash table (16-byte entries:
key, merged_id, rank). `pretok` (`pretok.asm`) splits the prompt into
Qwen-style pre-tokens first (regex-like class machine, `pt_class` `pretok.asm:42`)
so BPE matches the reference tokenizer. `tok_build_chat_prompt`
(`tokenizer.asm:265`) wraps text in the ChatML template.

### 3.6 Syscalls — `shared/syscalls.asm`
Tiny wrappers: `sys_openat`, `sys_mmap`, `sys_read`, `sys_write`, `sys_clock_ns`,
`sys_exit_group`, plus `str_len`/`str_eq`/`parse_u64`/`parse_f32`. This is the
entire "libc" of the program.

---

## 4. Bare-metal CPU OS (`02`)

This boots a real x86-64 machine (or QEMU) with no OS and chats with the model.

### 4.1 Boot chain — `02-baremetal-os/boot.asm`
1. **Multiboot 1 header** at `boot.asm:53` (`0x1BADB002`, flags `0x7`).
2. `_start` (`boot.asm:77`, 32-bit): zero `.bss`, save multiboot magic,
   build **page tables** (`boot.asm:114-166`) identity-mapping 0..16 GiB with 2 MiB
   huge pages, plus UC flags for LAPIC MMIO.
3. Enable **PAE → EFER.LME → CR0.PG** (`boot.asm:172-186`), load 64-bit GDT,
   `jmp long_mode_start` (`boot.asm:199`).
4. `long_mode_start`: set segments, load IDT, `check_cpu_features`,
   `enable_avx_fpu`, `call kernel_main` (`boot.asm:226`).
5. **UEFI path**: `uefi_entry64` (`boot.asm:244`) runs already in long mode,
   validates a handoff magic, reuses `build_identity_map64`, returns into
   `long_mode_start`.

### 4.2 Framebuffer console — `02-baremetal-os/fbcon.asm`
- `fb_init` (`fbcon.asm:30`) validates the Multiboot framebuffer, computes an
  integer scale (1–2×) and centered origin, builds a 16-entry palette from
  `cga_rgb`, and points `g_vga_base` at a shadow buffer.
- Each text cell is a 16-bit word: low byte = char, high byte = VGA attribute
  (fg low nibble, bg high nibble). `fb_draw_cell` (`fbcon.asm:169`) renders the
  8×8 font doubled vertically. `fb_redraw` (`fbcon.asm:276`) only repaints
  changed cells.
- **DragonNova theme**: `cga_rgb` (`fbcon.asm:301`) is our ember/gold palette;
  mirrored in `dragonnova/theme.inc`.

### 4.3 SMP — `02-baremetal-os/smp.asm`
`smp_init` (`smp.asm:62`) reads the LAPIC base from MSR `0x1B`, discovers APs via
ACPI MADT (`smp.asm:121`), installs a trampoline at `0x8000`, then
**INIT → 10 ms → SIPI → 200 µs → SIPI** (`smp.asm:154-202`) and waits up to
150 ms for `g_smp_online_cpus`.

### 4.4 Interrupts — `boot.asm`
`idt_setup_and_load` (`boot.asm:438`) fills 32 gates from `isr_stub_table`.
`isr_common` (`boot.asm:467`) prints `[PANIC] CPU Exception vec=… CR2=…`.
Vector 13 (#GP) is special (`boot.asm:524`): recoverable MSR probes use a flag so
a bad `rdmsr` doesn't panic.

### 4.5 REPL — `02-baremetal-os/kernel.asm`
`kernel_main` (`kernel.asm:140`): serial → fb → timer → USB → parse cmdline →
find `.asmbin` → `mem_init` → `smp_init` → `cpu_pm` → `model_init` → banner →
REPL. The REPL (`.repl_loop`, `kernel.asm:405`) dispatches slash commands
(`/bench`, `/turbo`, `/think`, `/sessions`, …) and otherwise calls
`run_inference` (`kernel.asm:959`) which encodes, prefills in slices, and streams
decode with Ctrl-R/BREAK checks.

---

## 5. GPU engine — dual paths (upstream SASS + DragonNova PTX)

This fork adds **two independent GPU implementations**:

### 5.1 Upstream SASS engine (`00-engine/kernels/sm86/*`) — older Ampere/Ada builds; upstream SM120 available
- **Status**: SM86 (Ampere 3090) ✅, SM89 (Ada 4090) ✅
- **Upstreamable**: NVRM bare-metal boot, 158 hand-written SASS kernels
- **Our hardware**: RTX 5060 Ti is SM120; older binaries are incompatible, separate upstream SM120 build awaits local validation

Build:
```bash
cd 00-engine
make TARGET=nvidia-ad10x bin/asm-llm-gpu  # Ampere/Ada only
```

### 5.2 DragonNova SM120 PTX path (`00-engine/spike-sm120/`) — Blackwell
**New in this fork.** Hand-written PTX compiled with `ptxas-blackwell -arch=sm_120`,
launched via libcuda (no nvcc, no CUDA toolkit). This path has reported RTX 5060 Ti results; RTX 5090 PTX testing is not established here.

#### Kernel coverage (11 / 11 PASS)
| Kernel | Purpose | Verified | Parity vs CPU |
|---|---|---|---|
| `smoke` | 256-thread vector add baseline | ✅ | exact |
| `q8block` | Q8_0 dequant + matmul stage 1 | ✅ | 1.1e-5 |
| `rmsnorm` | Layer norm | ✅ | 5.0e-7 |
| `argmax` | Token argmax (greedy sampling) | ✅ | 5.0e-7 |
| `rope` | Rotary position embeddings | ✅ | 2.7e-7 |
| `swiglu` | MLP gate activation | ✅ | 3.0e-4 |
| `softmax` | Attention softmax | ✅ | 8.4e-7 |
| `gqa` | Grouped-query attention (8 KV / 16 Q) | ✅ | 7.8e-5 |
| `f32mat` | FP32 matmul reference | ✅ | 3.5e-6 |
| `vadd` | Vector add (residual) | ✅ | exact |
| `matmul_q8` | Full Q8_0 matmul (tiled) | ✅ | rel < 1e-5 |

#### Full pipeline
- **`full_forward_host.c`** (`00-engine/spike-sm120/`): 28-layer Qwen3-0.6B forward.
  Result: **cosine similarity 1.0** vs CPU reference (not proof of bitwise equality).
- **`multi_forward_host.c`**: KV cache + per-position RoPE + causal mask.
  Result: Matches engine reference (16 tokens).
- **`gpu_generate_host.c`**: Autoregressive greedy generation.
  Result: **Bit-exact** vs engine greedy output (same token IDs).
- **`gpu_chat.py` / `./gpu-chat`**: End-to-end text-in / text-out chat.
  Performance: ~6.7 tok/s (bottleneck requires profiling; fused kernels pending).

Build & test:
```bash
cd 00-engine/spike-sm120
./run-all.sh                    # 11/11 kernels + full forward + generation
./gpu-chat "The capital of France is"
```

### 5.3 Why two paths?
- **SASS** (upstream): Upstream SM86/89 engine with VRAM batching.
- **PTX** (this fork): Separately developed SM120 implementation; serves as a proof-of-concept and
  hardware validation for Blackwell. Correctness-first, speed optimization pending.

### 5.4 Hardware compatibility matrix
| GPU | Arch | Upstream SASS | DragonNova PTX | Recommended |
|---|---|---|---|---|
| RTX 3090 | SM86 Ampere | ✅ | ❌ | Use SASS |
| RTX 4090 | SM89 Ada | ✅ | ❌ | Use SASS |
| RTX 5060 Ti | **SM120 Blackwell** | Pending local SASS validation | PTX reported working | Compare both |
| RTX 5090 | SM120 Blackwell | Upstream validated | Not locally verified | Use upstream baseline |
| H100 | SM90 Hopper | ❌ | ❌ (future) | — |
| RDNA3 / Intel Xe | — | ❌ | ❌ | — |

---

## 6. How to test this fork (phase-by-phase)

### 6.1 CPU inference
```bash
make all                    # Build CPU + OS + trainer
make dragonnova-run THREADS=4 NTOK=32
# Output: greedy generation, 2–4 tok/s (CPU-bound)
```

### 6.2 GPU inference (SM120 only; your RTX 5060 Ti)
```bash
cd 00-engine/spike-sm120
./run-all.sh                # Test all 11 kernels (should see: 11/11 PASS)
./gpu-chat "What is 2+2?"  # Interactive generation (~6.7 tok/s)
```

### 6.3 Bare-metal OS boot (QEMU)
```bash
qemu-system-x86_64 -enable-kvm -cpu host -m 2G -smp 4 \
    -kernel build/asm-llm-os.elf -initrd models/qwen3-0.6b-q8_0.asmbin -nographic
# Input: /help, /bench, /status, or just chat
```

### 6.4 Trainer
```bash
./build/asm-gpt-train  # Mini-GPT with Braille TUI, loss convergence visible
```

---

## 7. How to read the code (study order)

1. `shared/syscalls.asm` — learn the "no libc" syscall style.
2. `shared/matmul.asm` — the Q8_0 kernel; the heart of the engine.
3. `shared/transformer.asm` `transformer_forward` — see the layers.
4. `01-qwen3-inference/main.asm` `_start`→`run_tokens` — the driver.
5. `02-baremetal-os/boot.asm` — the OS boot.
6. `00-engine/` — only if you have Ampere/Ada hardware.

Build & run:
```bash
./build.sh
make dragonnova-run MODEL=models/qwen3-0.6b-q8_0.asmbin THREADS=4
```

## Upstream SM120 research baseline / Базовая версия SM120

[PR #132 porting notes](https://github.com/alesha-pro/llm.asm/blob/ac8685a0aa4b676d90ecd4ad006153501ab0cf0c/00-engine/PORTING_SM120.md) — pin `ac8685a0aa4b676d90ecd4ad006153501ab0cf0c` in a separate upstream checkout; build `make TARGET=nvidia-gb20x bin/asm-llm-gpu` from `00-engine`. RTX 5090 results are upstream-reported, not DragonNova RTX 5060 Ti measurements. Use Qwen3-0.6B-Q8_0.gguf and the documented llama.cpp verification procedure. Preserve the PTX path.
