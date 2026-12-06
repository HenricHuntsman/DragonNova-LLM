# DragonNova-LLM

**Beyond the stock engine. A pure x86-64 assembly LLM stack, rebuilt for *our* silicon.**

> DragonNova's own fork of [`alesha-pro/llm.asm`](https://github.com/alesha-pro/llm.asm)
> (MIT, original author credited). Same zero-bloat philosophy — but every number
> below was **measured on this machine**, not copied from a spec sheet.

New here? Read **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)** (coding walkthrough),
**[PROJECT.md](PROJECT.md)** (layout), and module docs:
[cpu](docs/cpu.md) · [os](docs/os.md) · [gpu](docs/gpu.md).
See **[ATTRIBUTION.md](ATTRIBUTION.md)** for the exact upstream-vs-DragonNova file breakdown
(what is the original author's MIT work and what this fork adds).

---

## Our machine (the real target)

| Component | Detected |
|---|---|
| CPU | AMD Ryzen 5 5600XT — 6C / 12T, AVX2 + FMA, 4.76 GHz |
| RAM | 64 GB (62 GiB usable) |
| GPU | **NVIDIA RTX 5060 Ti 16 GB — Blackwell, compute 12.0 (SM120), GB206** |
| Driver / CUDA | 595.104.02 · CUDA 13.2 |
| OS | Pop!_OS 26.04 LTS · kernel 7.2.15 |
| Toolchain | `ptxas-blackwell` + libcuda (no nvcc, no PyTorch) |

The upstream engine ships hand-assembled **SM86/SM89** SASS — it cannot run on a
Blackwell card. So the headline achievement of this fork is a **from-scratch SM120
GPU path** built directly in PTX (`ptxas-blackwell -arch=sm_120`) against libcuda.

---

## What actually works here

| Path | Status | Measured |
|---|---|---|
| **CPU inference** — Qwen3-0.6B Q8_0, pure NASM | ✅ | **43–62 tok/s** (best 2 threads, 61.6) |
| **Numerical kernels** — `test_math.py` vs NumPy | ✅ | **ALL PASS** (< 1e-6 abs/rel) |
| **Q4_K quant kernel** — `make test-q4` vs FP32 | ✅ | **ALL PASS** (rel_err ~1e-7, bit-exact split) |
| **GPU SM120 kernels** — 11 hand-written PTX kernels | ✅ | **11 / 11 PASS** |
| **GPU full 28-layer forward** (real weights) | ✅ | **bit-exact** vs CPU ref (cosine **1.0**), 0.969 vs engine |
| **GPU multi-token** (KV cache + per-pos RoPE + causal) | ✅ | matches engine (16) |
| **GPU autoregressive generation** | ✅ | **bit-exact** vs engine greedy |
| **GPU text-in / text-out chat** (`./gpu-chat`) | ✅ | coherent text, ~6.7 tok/s |
| **Any HuggingFace model** (Ollama backend, GPU + 64 GB RAM) | ✅ | ~100 tok/s on a 7B |
| **Bare-metal CPU OS** (Multiboot) | ✅ | boots in QEMU/KVM (BIOS text) |
| **Mini-GPT trainer** | ✅ | builds, loss 3.31 → 0.49 |
| UEFI GOP framebuffer (graphics) | ⚠️ | BIOS text works; UEFI GOP boot hangs at GRUB |
| Flagship 35B-A3B | ❌ | needs ≥ 24 GB VRAM (we have 16 GB) |

**Honest note on GPU speed:** the SM120 path is a *correctness* milestone, not yet a
speed win. The 28-layer M=1 forward (~196 tiny kernel launches/token, memory-bound)
dominates at ~6.7 tok/s. Real speedups need fused/batched matmul kernels — future work.

---

## Quick start

### Install as a real Linux CLI
```bash
make install                       # -> /usr/local (bin/dragonnova, lib, man page, model)
dragonnova doctor                  # engine + model + toolchain check
dragonnova run --raw -p "The capital of France is" -n 32
dragonnova chat -t 2               # interactive multi-turn
dragonnova bench                   # decode tok/s across 1/2/4/6/8/12 threads
sudo make uninstall                # remove (keeps per-user models)
```
`make install PREFIX=/opt/dn` or `DESTDIR=/tmp/stage` for packaging. The CLI is
stdlib-only Python; the engine is the statically-linked `asm-llm` binary. Config
lives in `~/.config/dragonnova/config`; models in `~/.local/share/dragonnova/`.
See `man dragonnova`.

### CPU (pure assembly, no emulator)
```bash
make all                 # builds build/asm-llm, asm-llm-os.elf, asm-gpt-train
./build/asm-llm -m models/qwen3-0.6b-q8_0.asmbin -p "Hello" -n 64 -t 4
```

### GPU (SM120, from-scratch PTX — text in / text out)
```bash
cd 00-engine/spike-sm120
./run-all.sh             # 11/11 kernels + forward + multi-token + generation
./gpu-chat "The capital of France is"
# gpu> . The capital of France is also the capital of the Republic of France...
```

### Any HuggingFace model (Ollama, GPU + RAM)
```bash
cd ../DragonNova-Studio && ./studio
/backend ollama
/model qwen2.5-coder:7b
```

### Bare-metal OS in QEMU
```bash
qemu-system-x86_64 -enable-kvm -cpu host -m 2G -smp 4 \
    -kernel build/asm-llm-os.elf -initrd models/qwen3-0.6b-q8_0.asmbin -nographic
```

---

## Architecture

```
 01-qwen3-inference/   CPU engine (pure x86-64 NASM) · Q8_0/Q4_K · AVX2
 02-baremetal-os/      Multiboot CPU OS · framebuffer theme · boots in QEMU
 03-minigpt-train/     From-scratch Mini-GPT trainer + Braille TUI
 00-engine/spike-sm120/  ★ NEW: SM120 GPU path (PTX + libcuda, no CUDA runtime)
 shared/               Reusable NASM math / matmul / transformer / tokenizer
 scripts/              HF → .asmbin exporter, model fetch, QA harness
```

### The SM120 GPU path (this fork's core work)
All kernels are hand-written PTX compiled with `ptxas-blackwell -arch=sm_120` and
launched via libcuda — **no nvcc, no CUDA toolkit, no driver shim**:

| Kernel | Verified |
|---|---|
| `smoke` | 256/256 exact |
| `q8block` | rel 1.1e-5 |
| `rmsnorm` / `argmax` | 5.0e-7 |
| `rope` / `swiglu` | 2.7e-7 / 3.0e-4 |
| `softmax` | 8.4e-7 |
| `gqa` (grouped-query attention) | 7.8e-5 |
| `f32mat` / `vadd` | 3.5e-6 / exact |
| full 28-layer forward | **cosine 1.0** vs CPU ref |
| multi-token (KV + RoPE + causal) | matches engine |
| autoregressive generation | **bit-exact** vs engine |

---

## Credits

- Original engine: **alesha-pro/llm.asm** (MIT). All core NASM/SASS is theirs.
- DragonNova-LLM fork: SM120 GPU path, CPU-first defaults, Studio interface, build tooling.

## License

MIT (inherited from upstream).