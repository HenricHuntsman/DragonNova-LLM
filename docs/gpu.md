# Module: GPU engine (`00-engine/`) — dual paths for Ampere/Ada (SASS) and Blackwell (PTX)

## Overview

This fork provides **two independent GPU inference paths**:
1. **Upstream SASS** (`00-engine/kernels/sm86/*`) — Ampere (SM86), Ada (SM89); upstream Linux dense-Qwen3 SM120 port available
2. **DragonNova PTX** (`00-engine/spike-sm120/`) — Blackwell (SM120) only

Upstream native SASS uses direct driver interfaces without libcuda; DragonNova PTX uses libcuda and an assembler at build time. SASS is hand-assembled machine code; PTX is hand-written and
compiled with `ptxas-blackwell -arch=sm_120`.

---

## Upstream SASS engine (`00-engine/kernels/sm86/`)

The older SM86/SM89 binaries do not run on Blackwell. Upstream now provides a separate SM120 build for Linux dense-Qwen3, validated on RTX 5090 ([porting notes](https://github.com/alesha-pro/llm.asm/blob/ac8685a0aa4b676d90ecd4ad006153501ab0cf0c/00-engine/PORTING_SM120.md)). RTX 5060 Ti SASS validation remains pending.

### Layout
| Path | Job |
|---|---|
| `targets/*.mk` | per-GPU manifest (sm86/sm89, driver, SASS arch) |
| `kernels/sm86/dense` | Llama/Qwen SASS kernels (158 hand-written) |
| `kernels/sm86/qwen35-moe` | Qwen3.5 MoE + DeltaNet (experimental) |
| `kernels/sm86/multi-arch` | multi-model support |
| `runtime/cli/` | `asm-llm` facade: GGUF → plan → exec backend |
| `runtime/http-server` | OpenAI-compatible inference server |
| `baremetal/` | UEFI loader + GA10x GPU driver + tiny OS (agent harness) |
| `tools/sass-toolchain/` | Python SASS assembler/disassembler/hazard auditor |

### Host → GPU paths
- **Linux**: `gguf.inc` parse → `plan.inc` VRAM plan → `gpu_model_init` → NVRM
  ioctls → weight DMA upload → QMD graph → pushbuffer submit → doorbell
  (`kernels/sm86/dense/main.asm:1`).
- **Bare metal**: `loader.asm` UEFI entry → `gpu_probe` → **M1** cold-boot GSP-RM
  firmware (`FWSEC-FRTS → Radix3 → GSP_INIT_DONE`) → **M2** RM allocation, GMMU v2
  setup, channel open (`0xC7C0` compute / `0xC7B5` copy), SM86 smoke test.

### Build (older Ampere/Ada builds; upstream SM120 available)
```bash
cd 00-engine
make TARGET=nvidia-ga10x bin/asm-llm-gpu  # 3090 / 4090
```

---

## DragonNova SM120 PTX path (`00-engine/spike-sm120/`)

**New in this fork.** Separately developed PTX implementation for Blackwell (RTX 5060 Ti reported; other GPUs require testing).
Hand-written kernels in PTX assembly, compiled with `ptxas-blackwell -arch=sm_120`,
launched via libcuda (no nvcc, no CUDA runtime, no NVRM ioctls — just libcuda for
context & memory).

### Kernel coverage (11 / 11 PASS)

| Kernel | Purpose | File | Verified | Parity vs CPU ref |
|---|---|---|---|---|
| `smoke` | 256-thread vector add baseline | `smoke.ptx:1` | ✅ | exact |
| `q8block` | Q8_0 dequant + matmul stage 1 | `q8block.ptx:1` | ✅ | 1.1e-5 |
| `rmsnorm` | Layer norm | `layers.ptx:rmsnorm` | ✅ | 5.0e-7 |
| `argmax` | Token argmax (greedy sampling) | `layers.ptx:argmax` | ✅ | 5.0e-7 |
| `rope` | Rotary position embeddings | `mlp.ptx:rope` | ✅ | 2.7e-7 |
| `swiglu` | MLP gate activation | `mlp.ptx:swiglu` | ✅ | 3.0e-4 |
| `softmax` | Attention softmax | `attn.ptx:softmax` | ✅ | 8.4e-7 |
| `gqa` | Grouped-query attention (8 KV / 16 Q) | `attn.ptx:gqa` | ✅ | 7.8e-5 |
| `f32mat` | FP32 reference matmul | `f32mat.ptx:1` | ✅ | 3.5e-6 |
| `vadd` | Vector add (residual) | `vadd.ptx:1` | ✅ | exact |
| `matmul_q8` | Full Q8_0 matmul (tiled) | `matmul_q8.ptx:1` | ✅ | rel < 1e-5 |

### Full pipeline

- **Full 28-layer forward** (`full_forward_host.c`): Loads Qwen3-0.6B weights into VRAM,
  runs all 28 transformer layers via PTX kernels.
  Result: **cosine similarity 1.0** vs CPU reference (not proof of bitwise equality).

- **Multi-token + KV cache** (`multi_forward_host.c`): 1 prefill + 16 decode tokens,
  paged KV cache (32 tokens/block), per-position RoPE, causal mask.
  Result: Matches engine reference generation (same token sequence).

- **Autoregressive generation** (`gpu_generate_host.c`): Greedy sampling loop
  (decode-only, one token per iteration, appending to KV cache).
  Result: **Bit-exact** vs engine greedy output (identical token IDs, same logits seed).

- **Text-in / text-out chat** (`gpu_chat.py` / `./gpu-chat`): End-to-end chat interface.
  Performance: ~6.7 tok/s (bottleneck requires profiling; fused kernels pending optimization).

### Build & test
```bash
cd 00-engine/spike-sm120

# Test all 11 kernels + forward + generation
./run-all.sh

# Interactive chat
./gpu-chat "The capital of France is"
```

### Code walkthrough (`spike-sm120/`)
| File | Purpose |
|---|---|
| `smoke.ptx`, `q8block.ptx`, ..., `matmul_q8.ptx` | Kernel definitions (hand-written PTX) |
| `full_forward_host.c` | Load weights, run 28 layers, compare vs CPU (`cpu_full_ref.c`) |
| `multi_forward_host.c` | Test KV cache + RoPE + causal mask |
| `gpu_generate_host.c` | Autoregressive generation (greedy) |
| `gpu_chat.py` / `gpu-chat` | Python chat wrapper + prebuilt binary |
| `run-all.sh` | Test harness: compile, run, verify (11/11 expected) |

---

## Why two paths?

| Aspect | Upstream SASS | DragonNova PTX |
|---|---|---|
| **GPU support** | SM86/SM89; upstream SM120 dense-Qwen3 | SM120 (5060 Ti reported) |
| **Maturity** | Established upstream implementation | Proof-of-concept (11 kernels) |
| **Performance** | Optimized (tiled matmul, VRAM batching) | Unoptimized (6.7 tok/s, bottleneck requires profiling) |
| **Code style** | Hand-assembled SASS (ISA-specific) | Hand-written PTX (portable across SM120) |
| **Purpose** | Full-featured inference engine | Blackwell validation + experimental prototype |
| **Next steps** | Fused kernels, batched prefill, MoE | Fused matmul, bandwidth optimization |

---

## Hardware support matrix

| GPU | Arch | Upstream SASS | DragonNova PTX | Recommended |
|---|---|---|---|---|
| RTX 3090 | SM86 | ✅ | ❌ | Use SASS |
| RTX 4090 | SM89 | ✅ | ❌ | Use SASS |
| RTX 5060 Ti | **SM120** | Pending local SASS validation | PTX reported working | Compare both |
| RTX 5090 | SM120 | Upstream validated | Not locally verified | Use upstream baseline |
| H100 | SM90 | ❌ | ❌ (future) | — |
| RDNA3 / Intel Xe | — | ❌ | ❌ | — |

---

## References

- **Upstream project**: https://github.com/alesha-pro/llm.asm (`00-engine/`)
- **DragonNova PTX path**: This fork's `00-engine/spike-sm120/`
- **Blackwell ISA**: NVIDIA Blackwell Architecture (compute capability 12.0, SM120)
- **PTX documentation**: https://docs.nvidia.com/cuda/parallel-thread-execution/


## Upstream SM120 research baseline / Базовая версия SM120

[PR #132 porting notes](https://github.com/alesha-pro/llm.asm/blob/ac8685a0aa4b676d90ecd4ad006153501ab0cf0c/00-engine/PORTING_SM120.md) — pin `ac8685a0aa4b676d90ecd4ad006153501ab0cf0c` in a separate upstream checkout; build `make TARGET=nvidia-gb20x bin/asm-llm-gpu` from `00-engine`. RTX 5090 results are upstream-reported, not DragonNova RTX 5060 Ti measurements. Use Qwen3-0.6B-Q8_0.gguf and the documented llama.cpp verification procedure. Preserve the PTX path.
