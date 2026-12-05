# DragonNova-LLM — Project Layout (v2.0 overhaul)

This fork reorganizes llm.asm into a **CPU-first** project with a clear config
layer, teaching docs, and the GPU engine demoted to legacy (it cannot run on our
Blackwell SM120 card).

```
DragonNova-LLM/
├── Makefile              # master targets: help / doctor / all / dragonnova-* / cpu
├── build.sh              # CPU build with nasm auto-detect (userspace fallback)
├── PROJECT.md            # this file
├── README.md             # overview
│
├── dragonnova/           # ── OUR config & identity ──
│   ├── config.mk         # MODEL, THREADS, CTX, PROMPT, RAM, SMP
│   ├── theme.inc         # ember/gold 16-colour palette (mirrors fbcon.asm)
│   └── logo.txt          # DragonNova ASCII logo
│
├── docs/                 # ── TEACHING ──
│   ├── ARCHITECTURE.md   # full field guide (start here)
│   ├── cpu.md            # CPU inference module
│   ├── os.md             # bare-metal OS module
│   └── gpu.md            # GPU engine (legacy on our HW)
│
├── shared/               # ── CPU engine (used by 01/02/03) ──
├── 01-qwen3-inference/   # Linux CLI (asm-llm)
├── 02-baremetal-os/      # bootable chat OS
├── 03-minigpt-train/     # GPT trainer
│
├── 00-engine/            # ── GPU engine (LEGACY: SM86/SM89 only) ──
├── 04..06/               # research (hypervisor / eBPF / zero-app)
│
├── scripts/              # exporters, ISO builders, fetch-model.sh, tests
└── tests/                # QA harness
```

## What changed vs upstream
1. **Rebrand** — DragonNova name, logo, ember/gold theme.
2. **Config layer** — `dragonnova/config.mk` drives all `dragonnova-*` targets.
3. **CPU-first** — `make` defaults to `help`; GPU is `gpu-legacy`.
4. **Teaching docs** — `docs/` explains every subsystem with file:line.
5. **Tooling** — `build.sh`, `scripts/fetch-model.sh`, `make doctor`.

## Quick start
```bash
make doctor
./build.sh
make dragonnova-fetch
make dragonnova-run THREADS=4
```