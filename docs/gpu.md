# Module: GPU engine (`00-engine/`) — does NOT run on our SM120

Runs an LLM on an NVIDIA Ampere/Ada GPU with **no CUDA, no driver, no libc** —
hand-assembled SM86 SASS machine code, and (bare metal) a from-scratch GSP-RM
firmware bring-up.

## Layout
| Path | Job |
|---|---|
| `targets/*.mk` | per-GPU manifest (sm86/sm89, driver, SASS arch) |
| `kernels/sm86/dense` | dense LLM (Llama/Qwen) SASS kernels |
| `kernels/sm86/qwen35-moe` | Qwen3.5 MoE + DeltaNet |
| `kernels/sm86/multi-arch` | multi-model |
| `runtime/cli` | `llm-asm` facade: GGUF → plan → exec backend |
| `runtime/http-server` | OpenAI-compatible server |
| `baremetal/` | UEFI loader + GA10x GPU driver + Tiny OS (agent harness) |
| `tools/sass-toolchain` | Python SASS assembler/disassembler/hazard auditor |

## Host → GPU
- Linux: `gguf.inc` parse → `plan.inc` VRAM plan → backend → NVRM ioctls → DMA
  upload → QMD graph → pushbuffer submit → doorbell.
- Bare metal: `loader.asm` → `gpu_probe` → M1 GSP-RM cold boot
  (`FWSEC-FRTS → Radix3 → GSP_INIT_DONE`) → M2 (RM alloc, GMMU v2, channels
  `0xC7C0` compute / `0xC7B5` copy, SM86 smoke).

## Status
| Arch | Linux | Bare-metal | SASS |
|---|---|---|---|
| SM86 (3090) | ✅ | ✅ | ✅ |
| SM89 (4090) | ✅ | ❌ | reuses SM86 |
| **SM120 (5060 Ti/5090)** | ❌ | ❌ | ❌ |
| RDNA3 / Xe | ❌ | ❌ | ❌ |

**Our RTX 5060 Ti is SM120 → not supported.** Porting needs new Blackwell SASS
encodings + GSP-FMC boot + QMD v05_00. See `00-engine/PORTING_GPU.md`.

## Build (on supported hardware)
```bash
make -C 00-engine TARGET=nvidia-ga10x
```