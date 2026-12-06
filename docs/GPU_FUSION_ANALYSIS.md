# GPU Fusion Analysis: MatMul + ResidualAdd Optimization

## Current Pipeline Bottleneck

**Full Forward One Token (28 layers)**:
```
Per layer:
1. x = embedding[token]  (from VRAM)
2. x_norm = rmsnorm(x)                    // 1 kernel launch
3. q = matmul(x_norm, Wq)                 // 1 kernel launch (256 threads)
4. k = matmul(x_norm, Wk)                 // 1 kernel launch
5. v = matmul(x_norm, Wv)                 // 1 kernel launch
6. q_norm = rmsnorm(q) per head           // 1 kernel launch
7. k_norm = rmsnorm(k) per head           // 1 kernel launch
8. q_rope = rope(q_norm, pos)             // 1 kernel launch (half threads)
9. k_rope = rope(k_norm, pos)             // 1 kernel launch
10. cache_k[pos] = k_rope                 // memcpy
11. cache_v[pos] = v_rope                 // memcpy
12. attn = gqa(q_rope, cache_k, cache_v)  // 1 kernel launch (NH threads)
13. o = matmul(attn, Wo)                  // 1 kernel launch (256 threads)
14. x = x + o  (RESIDUAL ADD)             // 1 kernel launch (256 threads) ← FUSION TARGET
15. x_norm = rmsnorm(x)                   // 1 kernel launch
16. g = matmul(x_norm, Wg)                // 1 kernel launch
17. u = matmul(x_norm, Wu)                // 1 kernel launch
18. act = swiglu(g, u)                    // fused matmul
19. d = matmul(act, Wd)                   // 1 kernel launch
20. x = x + d  (RESIDUAL ADD)             // 1 kernel launch ← FUSION TARGET
```

**Total Launches per Layer**: ~20 kernels  
**Total Launches per Forward (28 layers)**: ~560 kernel launches  
**But we decode 1 token at a time**: ~560 tiny launches with individual CUDA overhead

**Current Performance**: 6.7 tok/s  
**Launch Overhead**: Dominant cost (each launch ~1-2 microseconds + sync overhead)

---

## Fusion Opportunity #1: MatMul + ResidualAdd

**Current Implementation**:
```c
// two separate kernels:
{ unsigned K=QDIM,N=DIM; void*p[]={&dattn,&dWo,&doo,&K,&N,&K}; 
  CK(cuLaunchKernel(fmat,...));     // Launch 1: matmul(attn, Wo) → doo
}
{ unsigned uu=DIM; void*p[]={&dx,&doo,&dx,&uu}; 
  CK(cuLaunchKernel(fadd,...));     // Launch 2: dx = dx + doo
}
```

**Fused Kernel Opportunity**:
- Combine `matmul(attn, Wo)` **+** `add(result, residual)` into one kernel
- Saves 1 VRAM round-trip: `doo` → intermediate write + read
- Keep result in registers, add immediately
- Then write final `dx` once

**Files Involved**:
- `matmul_q8.ptx` (current matmul implementation)
- `vadd.ptx` (current add implementation)
- Need to create: `matmul_q8_add.ptx` (fused kernel)

---

## Fused Kernel Design: matmul_q8_add.ptx

### Signature (Pseudo-C)
```c
__global__ void matmul_q8_add_fused(
    int8_t  *A_quant,     // [K]        quantized activations
    float   *A_scales,    // [K/32]     per-block scales for A
    int8_t  *W_quant,     // [N][K]     quantized weights
    float   *W_scales,    // [N][K/32]  per-block scales for W
    float   *residual,    // [N]        residual vector to add
    float   *out,         // [N]        output = C + residual
    uint32_t K,
    uint32_t N
)
```

### Execution Model (SM120)
- **Thread Block**: (256 threads, 1 block)
- **Grid**: ((N + 255) / 256 blocks)
- Each block computes `N` output rows
- Each thread in a block computes one output row

### Pseudo-Algorithm (Per Thread)
```
// Thread i computes output[i] = sum_k W[i][k] * A[k] * A_scale[k/32] * W_scale[i][k/32] + residual[i]

acc = 0  (s32)
for k in 0..K-1:
    a_quant = A_quant[k]              (int8)
    w_quant = W_quant[i * K + k]      (int8)
    acc += a_quant * w_quant          (mad.lo.s32)

a_scale = A_scales[k / 32]            (float)
w_scale = W_scales[i * (K/32) + k/32] (float)
result = (float)acc * a_scale * w_scale  (cvt.f32.f32)

res_val = residual[i]                 (float)
out[i] = result + res_val             (add.f32)
```

### PTX Implementation Strategy
1. Load A, A_scales, W, W_scales, residual pointers
2. Each thread computes one row of output:
   - Int8 accumulation loop (like matmul_q8.ptx)
   - Convert to float (single scale multiply instead of two)
   - Add residual immediately (no intermediate write)
   - Write final result once to global memory

### Benefits
- **1 fewer kernel launch** (2 → 1 per matmul+add pair)
- **1 fewer VRAM round-trip** (save write + read of intermediate)
- **Reduced latency** per token decode
- **Same precision** (bit-exact if done carefully)

---

## Implementation Steps

### Phase 1: Create Fused Kernel (1 day)

**Step 1.1**: Analyze current kernels
- [x] matmul_q8.ptx (int8 accumulation + float scale)
- [x] vadd.ptx (simple vector add)
- Extract core algorithms

**Step 1.2**: Design matmul_q8_add.ptx
- [ ] Write PTX assembly
- [ ] Support both Q8_0 quantization formats (Q8_0 inline scale, or separate scales)
- [ ] Verify shared memory usage (minimal)
- [ ] Handle edge cases (N not divisible by 256, etc.)

**Step 1.3**: Create host harness
- [ ] matmul_q8_add_host.c (launch + verify)
- [ ] CPU reference (same logic as current)
- [ ] Bit-exact parity test

**Step 1.4**: Compile & test
- [ ] `ptxas-blackwell matmul_q8_add.ptx -arch=sm_120 -o matmul_q8_add.cubin`
- [ ] `./test-matmul_q8_add` (verify correctness)

### Phase 2: Integration (1 day)

**Step 2.1**: Create full_forward_fused.c
- [ ] Copy full_forward_host.c
- [ ] Replace matmul+vadd launches with fused kernel launches
- [ ] Keep bit-exact token output verification

**Step 2.2**: Test on Qwen3-0.6B
- [ ] Run 10-token generation
- [ ] Compare output tokens vs current pipeline (must match exactly)
- [ ] Measure kernel launch time reduction

**Step 2.3**: Benchmark
- [ ] Measure decode throughput: `6.7 tok/s` → target `~8-10 tok/s` (20-50% improvement)
- [ ] Profile: kernel launch overhead vs compute time
- [ ] Identify next fusion opportunity

### Phase 3: Optimize (Conditional)

**Step 3.1**: Fusion #2 (if time permits)
- [ ] Fused gqa + softmax + vadd
- [ ] Or: fused rope + matmul

**Step 3.2**: Benchmarking suite
- [ ] Create bench_fused.py (throughput, latency, overhead)
- [ ] Compare against current engine
- [ ] Generate performance report

---

## Code Structure

### File Locations
```
00-engine/spike-sm120/
├── matmul_q8.ptx              (existing, reference)
├── vadd.ptx                   (existing, reference)
├── matmul_q8_add.ptx          (NEW: fused kernel)
├── matmul_q8_host.c           (existing, reference host)
├── vadd_host.c                (existing, reference host)
├── matmul_q8_add_host.c       (NEW: fused kernel host)
├── full_forward_host.c        (existing, current pipeline)
├── full_forward_fused.c       (NEW: fused pipeline)
└── run-matmul-add.sh          (NEW: test script)
```

### Compilation
```bash
# Compile fused kernel
ptxas-blackwell -arch=sm_120 00-engine/spike-sm120/matmul_q8_add.ptx \
    -o 00-engine/spike-sm120/matmul_q8_add.cubin

# Compile host harness
gcc -O3 -Isrc \
    00-engine/spike-sm120/matmul_q8_add_host.c \
    -o build/test-matmul_q8_add -lcuda

# Test
./build/test-matmul_q8_add 00-engine/spike-sm120/matmul_q8_add.cubin
```

---

## Success Criteria

✅ **Correctness**:
- Fused kernel bit-exact parity with matmul + vadd (max relative error < 1e-5)
- Full forward pass tokens match current engine (bit-exact)
- 10+ token generation: identical output vs current

✅ **Performance**:
- Kernel launch count per forward: 560 → ~520 (7% reduction)
- Decode throughput: 6.7 → 8-10 tok/s (20-50% gain)
- Load overhead reduction: measure with cuEventRecord

✅ **Quality**:
- PTX compiles without warnings
- No register spill (verify with ptxas output)
- Shared memory usage: minimal (< 100 bytes)

---

## Next Fusion Candidates (After Fused MatMul+Add)

### Priority 2: Fused Attention (gqa + softmax + vadd)
- Current: 3 separate kernels
- Fused: 1 kernel, eliminates 2 VRAM writes
- Expected gain: ~15% per attention block

### Priority 3: Fused Rope + MatMul
- Combine position embedding with linear projection
- Eliminate rope temporary vector
- Expected gain: ~10% per q/k projection

### Priority 4: Fused MLP (gate + projection + residual)
- Combine swiglu + matmul + residual add
- 3 → 1 kernel per MLP block
- Expected gain: ~20% per MLP

**Cumulative Target**: 6.7 → 20+ tok/s (3x speedup)

---

## References

**Files**:
- [matmul_q8.ptx](/workspaces/DragonNova-LLM/00-engine/spike-sm120/matmul_q8.ptx) — current int8 matmul
- [vadd.ptx](/workspaces/DragonNova-LLM/00-engine/spike-sm120/vadd.ptx) — current residual add
- [matmul_q8_host.c](/workspaces/DragonNova-LLM/00-engine/spike-sm120/matmul_q8_host.c) — host launch code
- [full_forward_host.c](/workspaces/DragonNova-LLM/00-engine/spike-sm120/full_forward_host.c) — full pipeline

**Hardware**:
- RTX 5060 Ti (SM120, Blackwell)
- 16 GB VRAM
- 2560 CUDA cores

**Model**:
- Qwen3-0.6B Q8_0
- 28 layers, dim=576, hidden=1536, heads=8
- 643 MB weights

---

**Status**: Analysis complete. Ready for implementation.  
**Start Date**: Can begin immediately after Stream 1 (GPU tests) completes.
