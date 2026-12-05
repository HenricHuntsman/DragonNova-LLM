# Module: Bare-metal CPU OS (`02-baremetal-os/`)

Boots a machine with **no OS** and chats with Qwen3-0.6B. Multiboot 1, long mode,
own page tables, own framebuffer console, own SMP.

## Files & jobs
| File | Job |
|---|---|
| `boot.asm` | Multiboot header, 32→64-bit, page tables, IDT/ISR, MSR-safe probes |
| `kernel.asm` | `kernel_main`, boot banner (DragonNova logo), REPL, slash commands |
| `fbcon.asm` | linear framebuffer text console + 16-colour palette (DragonNova theme) |
| `drivers.asm` | COM1 serial, PS/2, USB xHCI |
| `smp.asm` | ACPI MADT AP discovery, INIT-SIPI-SIPI bring-up |
| `cpupm.asm` | turbo / HWP / APERF power management |
| `runtime.asm` | runtime support |
| `linker.ld` | link at 1 MiB, `.multiboot` first |
| `os_constants.inc` | ports, VGA, APIC, SMP constants |

## Boot in one breath
Multiboot magic → build 2 MiB-page identity map (0..16 GiB) → enable
PAE/LME/PG → long mode → load IDT → enable AVX → `kernel_main` → banner → REPL.

## Run in QEMU
```bash
make dragonnova-os-run MODEL=models/qwen3-0.6b-q8_0.asmbin
# or directly:
qemu-system-x86_64 -enable-kvm -cpu host -m 2G -smp 4 \
  -kernel build/asm-llm-os.elf -initrd models/qwen3-0.6b-q8_0.asmbin -nographic
```

## REPL commands
`/status /tokens /more /clear /new /think /nothink /bench /clock /turbo /halt /reboot /help`

## DragonNova skin
- Boot logo: `dragonnova/logo.txt` (printed gold).
- Palette: `cga_rgb` in `fbcon.asm:301`, mirrored in `dragonnova/theme.inc`.