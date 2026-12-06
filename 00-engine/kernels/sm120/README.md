# kernels/sm120/ — Blackwell (SM120) kernel pack — SEED

**Status: first native kernel VERIFIED on real hardware (RTX 5060 Ti, GB206,
compute 12.0).** This is the start of the SM120 pack. No full LLM yet — just the
M0 acceptance kernel plus the first verified ISA notes.

## Verified on this machine (2026-12-06)
- GPU: NVIDIA GeForce RTX 5060 Ti, GB206, PCI `10de:2d04`, compute 12.0, 16 GB.
- Driver: 595.104.02. Host: Pop!_OS 26.04.
- Toolchain used: Triton-bundled `ptxas-blackwell` (2026) + `cuobjdump` (2025).
  (`nvdisasm` 2025 predates SM120 decode — use `cuobjdump -sass`.)

## M0 acceptance test — PASS
`spike-sm120/` compiles `smoke.ptx` → `smoke.cubin` (sm_120) and launches it via
the stock libcuda driver API. Result on real hardware:
```
GPU     : NVIDIA GeForce RTX 5060 Ti
Compute : 12.0 (SM120)
check   : out[tid] == tid*3 + 1000 -> PASS (256/256)
```
Run it: `00-engine/spike-sm120/run.sh`

## Level 6 — Q8_0 int8 matmul — PASS (differential vs CPU)
`spike-sm120/matmul_q8.ptx` computes `C[m] = S[m] * sum_k W[m][k]*X[k]` (int8
weights/activations, int32 accumulate, per-row float scale — the engine's Q8_0
scheme). Verified against a CPU reference on real hardware:
```
problem : M=64 K=256  Q8_0 int8 matmul
check   : max_rel_err=0.000e+00 zeros=0/64 -> PASS
```
Run it: `00-engine/spike-sm120/run-matmul.sh`

## Level 7 — true Q8_0 block-scale matmul — PASS (the transformer primitive)
`spike-sm120/q8block.ptx` uses **per-32-block scales on both W and X** (the real
Q8_0 layout, block size 32):
`C[m] = sum_b (sW[m][b]*sX[b]) * dot_int8(W[m][b*32..], X[b*32..])`.
Verified vs CPU on real hardware:
```
problem : M=64 K=256  Q8_0 block-scale matmul (nb=8)
check   : max_rel_err=1.138e-05 -> PASS (M=64)
```
Run it: `00-engine/spike-sm120/run-q8block.sh`
This is the exact primitive the Q/K/V/O/MLP projections are built from.

## Level 7 — RMSNorm + argmax — PASS (more forward building blocks)
`spike-sm120/layers.ptx` adds two kernels used throughout the transformer:
- `rmsnorm`: `Y[i]=X[i]*rstd*W[i]`, `rstd=1/sqrt(mean(X^2)+eps)` — max_rel_err 5e-07.
- `argmax` : index of max of an f32 vector — gpu==cpu (66).
Run it: `00-engine/spike-sm120/run-layers.sh`

### Verified SM120 kernel inventory so far
| kernel | file | status |
|---|---|---|
| smoke (out=tid*3+base) | smoke.ptx | PASS |
| Q8_0 matmul (per-row scale) | matmul_q8.ptx | PASS exact |
| Q8_0 block matmul (per-32 scales) | q8block.ptx | PASS 1e-05 |
| RMSNorm | layers.ptx | PASS 5e-07 |
| argmax | layers.ptx | PASS exact |
| RoPE (split-half) | mlp.ptx | PASS 2.7e-07 |
| SwiGLU | mlp.ptx | PASS 3e-04 |
| softmax | attn.ptx | PASS 8.4e-07 |
| GQA attention (grouped) | gqa.ptx | PASS 7.8e-05 |
| f32 matmul (general) | f32mat.ptx | PASS 3.5e-06 |
| residual add (vadd) | vadd.ptx | PASS exact |
| **COMPLETE transformer layer** | layer_host.c | **PASS 3.2e-05** |
| **REAL Qwen3-0.6B layer 0** (real weights/dims) | real_layer_host.c | **PASS 4.4e-04** |
| **FULL 28-layer forward → real token** | full_forward_host.c | **cosine 0.969 vs engine (CPU ref)** |

### Level 7 — FULL 28-layer forward → real next token — WORKING
`spike-sm120/full_forward_host.c` loads the real `models/qwen3-0.6b-q8_0.asmbin`
(v2 Q8_0), dequantizes all 28 layers to f32, runs the complete forward (per-layer
KV cache, per-head QK-norm, RoPE θ=1e6, GQA 16Q/8KV, SwiGLU MLP) + final norm +
tied-embedding LM head + argmax, and prints the predicted next-token id.
```
./run-full-forward.sh            # TOKEN=9707 -> predicts a real token
```
**Key fix:** Q8 weights are stored `[out,in]` but the matvec is `[in,out]` — each
layer weight must be transposed after dequant. Before the fix the logits were
uncorrelated with the real engine (cosine 0.0); after (with f64 accumulation in
`f32mat`+`rmsnorm`) the **GPU matches the CPU f32 reference exactly (cosine 1.0)**
and both match `asm-llm` at **0.969** (top-5 overlap 21806/15846/3988; residual =
the engine's Q8 activation quantization). `cpu_full_ref.c` is the independent CPU
reference; `run-all.sh` builds & runs every test + the full forward.

### Level 7 — COMPLETE single transformer layer — PASS (full integration)
`spike-sm120/layer_host.c` wires every primitive into one Qwen3-style layer and
verifies the final hidden state against a CPU reference on real hardware:
```
rmsnorm -> f32mat(QKV) -> rope -> gqa -> f32mat(O) -> vadd
        -> rmsnorm -> f32mat(gate/up) -> swiglu -> f32mat(down) -> vadd
LAYER   : max_rel_err=3.157e-05 -> PASS   (HID=16 QH=4 KVH=2 HD=4 FF=32 S=8)
```
Run it: `00-engine/spike-sm120/run-layer.sh` (needs layers/f32mat/mlp/gqa/vadd cubins).
This proves the entire per-layer compute path is correct on SM120; the remaining
work to a real token is scaling dims to Qwen3-0.6B, KV-cache management across
positions, and loading real GGUF weights (all host-side orchestration).

### Gotchas learned (add to these as we go)
- Global thread id = `ctaid.x*ntid.x + tid.x` (blocks >1 need it).
- Float array address = base + i*4 (use a dedicated offset reg; never reuse a base).
- ptxas-blackwell: avoid combined 32-bit loop index; `mov.f32` needs `0.0`; use `mul.lo.u32`.

### Porting gotcha found (important)
`ptxas-blackwell` miscompiled a loop that used a **combined 32-bit index**
(`mad.lo.u32 idx, m, K, k` then `cvt.u64`). Symptom: only even lanes produced
correct/zero output. Fix: keep the row base and the loop offset as **separate
64-bit** values (`mul.wide.u32 row, m, K` + `cvt.u64.u32 off, k` + two `add.u64`).
The unrolled reference `dot4.ptx` and the fixed loop both pass exactly.

## First verified SM120 SASS (smoke kernel)
```
Function : smoke
.headerflags @"EF_CUDA_SM120 EF_CUDA_VIRTUAL_SM(EF_CUDA_SM120)"
/*0000*/ LDC R1, c[0x0][0x37c]
/*0010*/ S2R R7, SR_TID.X
/*0020*/ LDC R0, c[0x0][0x388]
/*0030*/ LDCU.64 UR4, c[0x0][0x358]      ; <-- uniform register (Blackwell)
/*0040*/ LDC.64 R2, c[0x0][0x380]
/*0050*/ IMAD R5, R7, 0x3, R0
/*0060*/ IMAD.WIDE.U32 R2, R7, 0x4, R2
/*0070*/ STG.E desc[UR4][R2.64], R5      ; <-- descriptor-based store
/*0080*/ EXIT
```

## Key SM120 deltas vs SM86 (seed catalogue — to be extended)
1. **Uniform datapath**: `UR` registers (e.g. `LDCU.64 UR4, ...`) hold
   per-CTA-uniform values; used for descriptors.
2. **Descriptor-based memory ops**: `STG.E desc[URn][R..]` — global address is a
   descriptor fetched into a uniform register, not a plain 64-bit register.
3. `S2R R7, SR_TID.X` / `LDC` / `IMAD` / `IMAD.WIDE.U32` / `EXIT` / `BRA` are
   unchanged in spirit from SM86 (same 128-bit encoding family, new opcodes for
   the uniform/descriptor forms).
4. PTX needs `.version 8.7` + `.target sm_120` for `ptxas-blackwell`.

## Still missing (next levels)
- Full decode kernel set: `k_embed`, `k_rmsnorm`, `k_gemv_q4k`, `k_gemv_q8`,
  `k_rope`, `k_attn`, `k_swiglu`, `k_argmax`.
- Extend `tools/sass-toolchain/isa.py` with SM120 opcodes (UR, desc forms).
- Linux NVRM channel/QMD path for SM120 (compute class, QMD v05_00) so the
  engine can submit its own SASS without PTX.
- Bare-metal GSP-FMC boot (Level 9).

## How this maps to the roadmap
- Level 3 (toolchain + instruction catalogue): **started** (this file).
- Level 5 (native GPU compute kernel): **M0 done** (smoke).
- Level 6 (quantised matrix operations): **done** (Q8_0 matmul, exact vs CPU).
- Level 7 (GGUF model inference): **primitives + full layer + FULL 28-layer forward
  WORKING** — real Qwen3-0.6B produces a real next-token on SM120; CPU f32 ref
  matches the asm-llm engine at 0.969 cosine. Remaining = Q8 activation quant to
  match the engine exactly, multi-token prefill (KV across positions), tokenizer
  + sampling loop for continuous generation.
- Levels 4/9 (NVRM channel/DMA, bare-metal): pending.