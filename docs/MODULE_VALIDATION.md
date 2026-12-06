# Module Validation — 04 / 05 / 06

Locally executed 6 Dec 2026 (Pop!_OS 26.04, Ryzen 5 5600XT). These modules were
previously "present but unvalidated".

## 05-ebpf-jev — PASS
- `make src/parity_check` (needs `libjson-c-dev`) builds clean.
- `src/parity_check ml/out/ebpf_jev_model.bin ml/out/parity_vectors.json`
  → `500 vectors, maximum embedding/state/score difference 0 LSB` (exit 0).
- Full `make all` (eBPF warden) additionally needs `clang`/`bpftool` + kernel
  `vmlinux.h`; the ML parity core is proven without them.

## 06-zero-app-os — PASS (full QEMU)
- `make` → static ELF (121 KB, "no dynamic section").
- `make test` (`scripts/verify_qemu.py`, needs `python3-pil`) under KVM:
  - Booted 1024x768x32 bare-metal kernel to shell
  - 6/6 built-in selftest with exact source-line fault attribution
  - mouse_box render + PS/2 mouse move + LMB color change
  - PS/2 ESC preempts Ring 3 app back to shell
  - #PF red diagnostic HUD on supervisor top bar
  - live micro-asm assembled, drew box, exited code=42
  - clean ACPI poweroff (exit 0)
  → `ALL VERIFICATION CHECKS PASSED`

## 04-ring1-kernel-surgeon — BUILD PASS
- `make hv` → `build/surgeon.elf` (74 KB, freestanding, `-Werror`) clean.
- `make iso` needs `guest/vmlinuz` (external Linux kernel) + initramfs + a 2B
  `.r1m` model; full nested-KVM boot (`verify_stage1.py`, OVMF + `+svm`) requires
  those external artifacts, not in-repo. Hypervisor code builds and links clean.

## Dependencies used
`libjson-c-dev`, `python3-pil` (apt); `nasm` 3.01 (userspace `~/.local`).