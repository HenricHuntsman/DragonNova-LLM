# Attribution & Derivation

DragonNova-LLM is a **derivative work** of [`alesha-pro/llm.asm`](https://github.com/alesha-pro/llm.asm)
by **Alexey Fateev (alesha-pro)**, used under the MIT License. This document records
exactly what is the original author's work and what is the DragonNova fork's own work,
so the derivation is transparent and the original copyright is honored.

## License

```
MIT License

Copyright (c) 2026 Alexey Fateev (alesha-pro)   <-- original author, retained

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, ...
```

The original copyright notice is **retained in full** in `LICENSE`, as the MIT
License requires. Nothing in this fork removes or obscures it.

## Derivation at a glance (vs upstream `ac8685a`)

| Category | Files | Meaning |
|---|---|---|
| **Identical to upstream** | 567 | Original author's files, byte-for-byte unchanged. |
| **Modified from upstream** | 11 | Original author's files the fork edited (rebrand / theme / build / CI). |
| **Original to DragonNova** | 73 | New files created by this fork (not in upstream). |
| **Total** | 651 | |

## Original author's work (upstream, MIT, © Alexey Fateev)

The entire engine is his: `shared/` (math, matmul, transformer, tokenizer, syscalls),
`01-qwen3-inference/`, `02-baremetal-os/`, `03-minigpt-train/`, `04-ring1-kernel-surgeon/`,
`05-ebpf-jev/`, `06-zero-app-os/`, and the SM86/SM89 GPU engine in `00-engine/`.
567 of these files are unchanged; 11 are edited by the fork (below).

### The 11 files the fork modified (his code, our edits)
| File | What the fork changed |
|---|---|
| `01-qwen3-inference/main.asm` | Rebrand banner / CLI text to DragonNova. |
| `02-baremetal-os/kernel.asm` | Rebrand prompt/banner to `DragonNova>`; theme hookup. |
| `02-baremetal-os/fbcon.asm` | Ember/gold framebuffer palette. |
| `02-baremetal-os/README.md` | Document the fork's OS. |
| `06-zero-app-os/Makefile` | Build the refactored `shared/usb/` stack (xhci + hid). |
| `06-zero-app-os/README.md` | Document the fork's module. |
| `Makefile` (root) | Add `install`/`uninstall`/`dist` targets, USB build rules, `doctor`. |
| `README.md` | Describe the fork, honest measured numbers, credits. |
| `scripts/test_qemu_boot.py` | Accept the rebranded `DragonNova>` prompt (CI fix). |
| `scripts/verify_os.py` | Rebrand / path adjustments. |
| `.gitignore` | Ignore build + release artifacts. |

## Original to DragonNova (this fork's own work, 73 files)

### ★ From-scratch Blackwell SM120 GPU path — `00-engine/spike-sm120/` (50 files)
Upstream's GPU engine targets SM86/SM89 SASS only and cannot run on Blackwell.
This fork adds a **new, independent** GPU path written directly in PTX, compiled with
`ptxas-blackwell -arch=sm_120` and launched via libcuda (no nvcc, no CUDA runtime):
- Hand-written PTX kernels: `smoke`, `q8block`, `layers` (rmsnorm+argmax), `mlp`
  (rope+swiglu), `attn` (softmax), `gqa` (grouped-query attention), `f32mat`, `vadd`,
  `matmul_q8`, `matvec`, `dot4`.
- Host harnesses: `full_forward_host.c` (full 28-layer forward, bit-exact),
  `multi_forward_host.c` (KV cache + per-position RoPE + causal),
  `gpu_generate_host.c` (autoregressive greedy generation, bit-exact),
  `gpu_chat.py` + `gpu-chat` (text-in / text-out chat).
- CPU reference (`cpu_full_ref.c`) and `run-all.sh` (11/11 kernels PASS).
- `00-engine/kernels/sm120/` and `00-engine/baremetal/drivers/nvidia_gb20x/` — SM120
  metadata / driver notes.

### Installable Linux CLI
- `dragonnova/cli.py`, `bin/dragonnova`, `dragonnova-llm` — `run/chat/bench/doctor/models/version`.
- `docs/dragonnova.1` — man page.
- `completion/dragonnova.bash`, `completion/dragonnova.zsh` — shell completion.

### Documentation & tooling
- `docs/ARCHITECTURE.md`, `docs/cpu.md`, `docs/gpu.md`, `docs/os.md`, `docs/INSTALL.md`,
  `docs/MODULE_VALIDATION.md`.
- `VERIFICATION.md`, `UPSTREAM_EVIDENCE.md`, `PROJECT.md`, `build.sh`.
- `integration/opencode/` — OpenCode config + README.
- `dragonnova/` — theme (`theme.inc`, `logo.txt`), `config.mk`, `SYSTEM.md`.
- `scripts/` (1 fork script) and the SM120 spike `run-*.sh` harnesses.

## Summary

- **Original engine (CPU, OS, trainer, SM86 GPU):** © Alexey Fateev, MIT — retained.
- **Fork's additions (SM120 GPU, CLI, Studio, theme, docs, CI, packaging):** DragonNova.
- **No attribution has been removed.** This fork is a credited derivative work, not a
  from-scratch rewrite, and it does not claim the original author's code as its own.