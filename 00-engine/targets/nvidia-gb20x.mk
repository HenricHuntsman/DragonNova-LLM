# Target profile: NVIDIA Blackwell GB20x (SM120, compute capability 12.0)
# Status: SCAFFOLD ONLY — no SM120 SASS kernels or GSP-FMC driver exist yet.
# This manifest lets `make TARGET=nvidia-gb20x` reach the "missing piece" errors
# cleanly instead of silently building an Ampere binary.
#
# Our card (verified on this machine):
#   Name        : NVIDIA GeForce RTX 5060 Ti (Palit)
#   PCI         : 10de:2d04 (GB206), rev a1
#   Compute cap : 12.0
#   VRAM        : 16311 MiB
#   Driver      : 595.104.02 (CUDA 13.2)
#
# Required work (see 00-engine/PORTING_GPU.md "Blackwell SM120"):
#   - kernels/sm120/ pack (new SASS encodings + tcgen05 / FP4 / FP8)
#   - baremetal/drivers/nvidia_gb20x/ (GSP-FMC boot, no SEC2 BooterLoad)
#   - QMD v05_00, Blackwell compute class (0xCD97 class family)

TARGET_NAME       := nvidia-gb20x
GPU_VENDOR        := nvidia
GPU_ISA           := sm120
GPU_KERNEL_DIR    := sm120
SASS_ARCH         := SM120
GPU_DRIVER        := nvidia_gb20x
GSP_FIRMWARE      ?=
BAREMETAL_DEFINES := -DQWEN35_ENGINE -DGPU_TARGET_GB20X

# Known SKUs for this family (for the driver's pci_ids table):
#   GPU_SKU 0x10de, 0x2d04, 1, k_sku_5060ti, k_tdp_180w   ; GB206 RTX 5060 Ti (this box)
#   GPU_SKU 0x10de, 0x2b85, 1, k_sku_5090,   k_tdp_575w   ; GB202 RTX 5090
#   GPU_SKU 0x10de, 0x2b81, 1, k_sku_5080,   k_tdp_360w   ; GB203 RTX 5080