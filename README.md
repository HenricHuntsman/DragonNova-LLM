# DragonNova-LLM

**A pure x86-64 assembly LLM engine — DragonNova's own fork of `llm.asm`.**

> New here? Read **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)** (full coding
> walkthrough) and **[PROJECT.md](PROJECT.md)** (layout). Module docs:
> [cpu](docs/cpu.md) · [os](docs/os.md) · [gpu](docs/gpu.md).

This is a rebranded, CPU-first derivative of [alesha-pro/llm.asm](https://github.com/alesha-pro/llm.asm)
(kept the MIT license and the original author's credit). The goal of this fork is to
build and run **on our own hardware** (Ryzen 5 5600XT + RTX 5060 Ti / Blackwell) and to
strip the marketing back to what actually works here.

## Status on our machine

| Path | Works here? | Notes |
|---|---|---|
| Phase 01 — CPU inference (Qwen3-0.6B Q8_0) | ✅ | ~58 tok/s decode @ 4 threads |
| Phase 02 — Bare-metal CPU OS (Multiboot) | ✅ | boots in QEMU/KVM |
| Phase 03 — Mini-GPT trainer | ✅ | builds |
| 00-engine GPU (SM86/SM89 SASS) | ❌ | needs Ampere/Ada; **Blackwell SM120 unimplemented** |
| Flagship 35B-A3B model | ❌ | needs ≥24 GB VRAM (we have 16 GB) |

## Build (CPU)

```bash
# needs nasm + binutils (ld, objcopy)
make all            # builds asm-llm, asm-llm-os.elf, asm-gpt-train
```

Or run `./build.sh` which auto-detects nasm (including a userspace copy).

### DragonNova targets (config in `dragonnova/config.mk`)

```bash
make dragonnova-fetch                                   # download + export Qwen3-0.6B
make dragonnova-run   MODEL=models/qwen3-0.6b-q8_0.asmbin THREADS=4
make dragonnova-os-run MODEL=models/qwen3-0.6b-q8_0.asmbin   # boot OS in QEMU
```

## DragonNova redesign (v1.1)

- **Custom ember/gold 16-colour framebuffer theme** (`02-baremetal-os/fbcon.asm`, mirrored in `dragonnova/theme.inc`).
- **DragonNova ASCII logo** on the boot banner (`dragonnova/logo.txt`).
- `dragonnova/` config layer + `scripts/fetch-model.sh` model fetcher.
- CPU-first `make dragonnova-*` targets.

## Run

```bash
# export a HF Qwen3 model to .asmbin (once)
python3 scripts/export_weights.py --model-dir models/qwen3-0.6b-bf16 \
    --out models/qwen3-0.6b-q8_0.asmbin --scale-dtype fp16

# CPU inference
./build/asm-llm -m models/qwen3-0.6b-q8_0.asmbin -p "Hello" -n 64 -t 4

# bare-metal OS in QEMU
qemu-system-x86_64 -enable-kvm -cpu host -m 2G -smp 4 \
    -kernel build/asm-llm-os.elf -initrd models/qwen3-0.6b-q8_0.asmbin -nographic
```

## Credits

- Original engine: **alesha-pro/llm.asm** (MIT). All core NASM/SASS is theirs.
- DragonNova-LLM fork: rebrand + CPU-first defaults + build tooling.

## License

MIT — see [LICENSE](LICENSE).