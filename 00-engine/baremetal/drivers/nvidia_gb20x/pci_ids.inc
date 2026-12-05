; ============================================================================
; drivers/nvidia_gb20x/pci_ids.inc - Blackwell (SM120) GPU Table — SCAFFOLD
;
; NOT wired into any build yet (no driver.inc / kernels/sm120). Provided so the
; SKU list for the RTX 50-series is captured in one place for whoever ports it.
; Format matches drivers/nvidia_ga10x/pci_ids.inc (GPU_SKU macro).
; ============================================================================

%macro GPU_SKU 5
    dd ((%2 << 16) | %1)
    dd %3
    dd (%4 - gpu_pci_id_table)
    dd (k_arch_sm120 - gpu_pci_id_table)
    dd (%5 - gpu_pci_id_table)
    dd 0
%endmacro

align 8, db 0
gpu_pci_id_table:
    ; --- GB206 (this machine) ---
    GPU_SKU 0x10de, 0x2d04, 1, k_sku_5060ti, k_tdp_180w
    ; --- GB202 / GB203 (desktop) ---
    GPU_SKU 0x10de, 0x2b85, 1, k_sku_5090,   k_tdp_575w
    GPU_SKU 0x10de, 0x2b81, 1, k_sku_5080,   k_tdp_360w