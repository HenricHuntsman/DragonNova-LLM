# System profile — what runs here

Auto-generated from this machine. Update when hardware changes.

## Hardware
| Part | Detail |
|---|---|
| CPU | AMD Ryzen 5 5600XT (6C/12T, Zen 3, AVX2+FMA+F16C) |
| RAM | 62 GiB |
| GPU | **NVIDIA RTX 5060 Ti** — GB206, PCI `10de:2d04`, **compute 12.0 (SM120)**, 16 GB |
| Driver | 595.104.02 (CUDA 13.2) |
| OS | Pop!_OS 26.04, kernel 7.2.15 |

## What works
- ✅ CPU inference (`make dragonnova-run`) — Qwen3-0.6B Q8_0, ~58 tok/s @ 4 threads.
- ✅ Bare-metal CPU OS in QEMU (`make dragonnova-os-run`).
- ✅ Trainer (Phase 3) builds.

## What does NOT work (and why)
- ❌ GPU engine (`00-engine`) — only SM86 (Ampere) / SM89 (Ada) SASS exist.
  Our card is **SM120 (Blackwell, compute 12.0)** → `kernels/sm120/` and a
  GSP-FMC driver are unimplemented. Scaffolding added:
  `00-engine/targets/nvidia-gb20x.mk`, `drivers/nvidia_gb20x/`.
- ❌ 35B flagship — needs ≥24 GB VRAM (we have 16 GB).

## Missing toolchain on this box
- `nasm` (workaround: `./build.sh` uses a userspace copy, or `sudo apt install nasm`)
- `nvdisasm` / `cuobjdump` (CUDA binutils — only needed for GPU port work)