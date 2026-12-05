# Bare-Metal GPU Driver: nvidia_gb20x (Blackwell SM120) — SCAFFOLD

**Status: NOT IMPLEMENTED.** This directory is a placeholder so the build and
porting checklist have a concrete target for our card. Nothing here boots a GPU.

Target card (this machine): **RTX 5060 Ti (GB206, 10de:2d04, compute 12.0, 16 GB)**.

## What must be implemented (vs the Ampere `nvidia_ga10x` driver)
1. `pci_ids.inc` — add `GPU_SKU 0x10de, 0x2d04, 1, k_sku_5060ti, k_tdp_180w`
   (plus 5090 `0x2b85`, 5080 `0x2b81`, etc.).
2. `driver_init_hw` — **GSP-FMC** boot: Blackwell powers on the GSP RISC-V
   directly (no SEC2 `BooterLoad` / FWSEC-FRTS like Ampere). New firmware
   layout, new message queues.
3. **GMMU v3 / new page tables** and **QMD v05_00** (512 B, not v03_00 256 B).
4. **Blackwell compute class** (0xCD97 family) + new copy engine class.
5. `kernels/sm120/` SASS pack (new encodings, `tcgen05`, FP4/FP8 tensor cores).

See `00-engine/PORTING_GPU.md` §"Blackwell (SM120)" and `targets/nvidia-gb20x.mk`.

Until then, use the **CPU engine** (`make dragonnova-run`) — it runs today.