# DragonNova-LLM

DragonNova-LLM explores local inference in x86-64 assembly, from CPU execution to experimental GPU kernels. Start with the [verification notes](VERIFICATION.md) for test conditions and recorded results.

**2027 readiness:** [audit, local test results, reproducible checks and release gates](docs/2027-READINESS.md). This remains an experimental research project; fresh native and SM120 validation are required before release.

🌍 **Language Support:**
[🇬🇧 English](README.md) · [🇷🇺 Русский](README.ru.md) · [All Languages](docs/LANGUAGES.md) | 📊 [Community Multilingual Initiative](https://github.com/HenricHuntsman/DragonNova-LLM/issues/1)

> DragonNova's own fork of [`alesha-pro/llm.asm`](https://github.com/alesha-pro/llm.asm)
> (MIT, original author credited). Same zero-bloat philosophy — but results below are historical project-reported measurements; environments and methods must be matched for comparisons.

New here? Read **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)** (coding walkthrough),
**[PROJECT.md](PROJECT.md)** (layout), and module docs:
[cpu](docs/cpu.md) · [os](docs/os.md) · [gpu](docs/gpu.md).
See **[ATTRIBUTION.md](ATTRIBUTION.md)** for the exact upstream-vs-DragonNova file breakdown
(what is the original author's MIT work and what this fork adds).

---

## Recorded reference machine (historical test environment)

The configuration below records an earlier test environment, not necessarily the current workstation configuration. Compare results using the exact software versions and hardware recorded for each run.

| Component | Detected |
|---|---|
| CPU | AMD Ryzen 5 5600XT — 6C / 12T, AVX2 + FMA, 4.76 GHz |
| RAM | 64 GB (62 GiB usable) |
| GPU | **NVIDIA RTX 5060 Ti 16 GB — Blackwell, compute 12.0 (SM120), GB206** |
| Driver / CUDA | 595.104.02 · CUDA 13.2 |
| OS | Pop!_OS 26.04 LTS · kernel 7.2.15 |
| Toolchain | `ptxas-blackwell` + libcuda (no nvcc, no PyTorch) |

Upstream now supports Linux dense-Qwen3 inference on Blackwell SM120 via native SASS (PR #132; [pinned porting notes](https://github.com/alesha-pro/llm.asm/blob/ac8685a0aa4b676d90ecd4ad006153501ab0cf0c/00-engine/PORTING_SM120.md)), validated upstream on RTX 5090. DragonNova retains its separately developed experimental SM120 PTX path using libcuda. Upstream SASS validation on our RTX 5060 Ti and a controlled comparison remain pending.

---

## What actually works here

| Path | Status | Measured |
|---|---|---|
| **CPU inference** — Qwen3-0.6B Q8_0, pure NASM | ✅ | **43–62 tok/s** (best 2 threads, 61.6) |
| **Numerical kernels** — `test_math.py` vs NumPy | ✅ | **ALL PASS** (< 1e-6 abs/rel) |
| **Q4_K quant kernel** — `make test-q4` vs FP32 | ✅ | **ALL PASS** (rel_err ~1e-7, bit-exact split) |
| **GPU SM120 kernels** — 11 hand-written PTX kernels | ✅ | **11 / 11 PASS** |
| **GPU full 28-layer forward** (real weights) | ✅ | cosine **1.0** vs CPU reference, 0.969 vs engine; not proof of bitwise equality |
| **GPU multi-token** (KV cache + per-pos RoPE + causal) | ✅ | matches engine (16) |
| **GPU autoregressive generation** | ✅ | **bit-exact** vs engine greedy |
| **GPU text-in / text-out chat** (`./gpu-chat`) | ✅ | coherent text, ~6.7 tok/s |
| **Supported models** (Ollama backend, GPU + 64 GB RAM) | ✅ | ~100 tok/s on a 7B |
| **Bare-metal CPU OS** (Multiboot) | ✅ | boots in QEMU/KVM (BIOS text) |
| **Mini-GPT trainer** | ✅ | builds, loss 3.31 → 0.49 |
| UEFI GOP framebuffer (graphics) | ⚠️ | BIOS text works; UEFI GOP boot hangs at GRUB |
| Flagship 35B-A3B | ❌ | needs ≥ 24 GB VRAM (we have 16 GB) |

**Honest note on GPU speed:** the SM120 path is a *correctness* milestone, not yet a
speed win. The 28-layer M=1 forward (~196 reported kernel launches/token; bottleneck requires profiling)
dominates at ~6.7 tok/s. Fused/batched matmul is a proposed optimization, not a measured improvement.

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

### Optional supported models (Ollama, GPU + RAM)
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
---

## Research status — 2026-12-06

| Area | Evidence / next step |
|---|---|
| CPU | Historical workstation report: 43–62 tok/s; Codespaces session reports 24.55 and 32.32 tok/s in separate runs. Not directly comparable. |
| Configuration | Session reports 49/49 checks passed; not a full engine test. |
| PTX | Historical 11/11 kernel tests and ~6.7 tok/s chat; repeat on target hardware. |
| Upstream SASS | RTX 5090 validation documented upstream; RTX 5060 Ti validation pending. |
| CI and release | Verify actual workflow results and released artifacts before claiming readiness. |
| GPU optimization | Profile first; then test fusion against a reproducible baseline. |

No overall completion percentage or active agent count is asserted. Historical planning documents are retained for reference, not live status. Kilo and OpenCode are coding tools, while Ollama is an inference service; no superiority claim is supported by unmatched benchmarks.

See [STATUS_DASHBOARD.md](STATUS_DASHBOARD.md) and [SESSION_SUMMARY.md](SESSION_SUMMARY.md) for historical session records.

### Contributing & Community

We're building DragonNova as an international open-source project. Help us in several ways:

**🌍 Multilingual Support**  
We're translating DragonNova to Russian and other languages. Interested? Check out:
- [**Russian Documentation Initiative** (Issue #1)](https://github.com/HenricHuntsman/DragonNova-LLM/issues/1) — Help translate docs, CLI, and interface
- [docs/LANGUAGES.md](docs/LANGUAGES.md) — Add your language
- [docs/MULTILINGUAL_INITIATIVE.md](docs/MULTILINGUAL_INITIATIVE.md) — Full planning & contribution workflow

**📚 Documentation & Guides**  
- Improve README, installation guides, or technical docs
- Translate existing documentation
- Share real-world usage examples

**🔧 Development**  
- Optimize GPU kernels (target: 20+ tok/s via fused matmul)
- Port to ARM64 or other CPU architectures
- Improve CI/CD and testing infrastructure

**🧪 Testing & Verification**  
- Test on your hardware (especially Blackwell GPUs)
- Report compatibility issues
- Provide performance benchmarks

**See [CONTRIBUTING.md](CONTRIBUTING.md) for detailed guidelines.**

