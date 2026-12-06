# GPU Fused Matmul Kernels — Performance Optimization Spike

**Goal**: Prototype batched/fused matmul to improve 6.7 tok/s → 20+ tok/s

**Current Bottleneck**: 196 tiny kernel launches per token (memory-bound)

---

## 1. Analysis Phase

### Current Kernel Structure (spike-sm120/)
- Individual kernels: q8block, matmul_q8, vadd, etc.
- Launches per forward: ~7 layers × 28 ops/layer ≈ 196 launches
- Memory bandwidth: Limited by kernel launch overhead
- Occupancy: Sub-optimal (small blocks, high latency)

### Why Fusion Helps
- Reduce launch overhead (1 big kernel vs 196 small)
- Eliminate intermediate writes to VRAM (keep in registers/smem)
- Increase occupancy (larger work per launch)
- Better memory coalescing

---

## 2. Fusion Candidates (Priority Order)

### High Impact (Implement First)
**A. Fused Q8 Matmul + Residual Add**
- Current: matmul_q8() → vadd()
- Fused: single kernel combines Q8 dequant + matmul + add
- Saves 1 VRAM round-trip per token
- Estimated speedup: 1.5–2x for decoder

**B. Fused Attention (softmax + matmul)**
- Current: gqa() (compute attention) → separate softmax() → vadd()
- Fused: combined kernel
- Saves intermediate writes
- Estimated speedup: 1.2–1.5x

**C. Fused RoPE + Linear**
- Current: rope() → matmul_q8() → vadd()
- Fused: combine position embeddings + projection
- Saves setup time
- Estimated speedup: 1.1–1.3x

### Medium Impact (Implement Second)
**D. Batched Matmul (Multi-Token Prefill)**
- Current: prefill processes tokens in serial
- Fused: batch multiple tokens into one matmul
- Huge speedup for prefill (3000+ tok/s target)
- More complex (requires KV cache management)

---

## 3. Implementation Strategy

### Phase 1: Fused Q8 Matmul (2-3 days)
1. Analyze matmul_q8.ptx + vadd.ptx
2. Create matmul_q8_add.ptx (combined kernel)
3. Reimplement full_forward_host.c to use fused kernel
4. Benchmark: measure tok/s improvement
5. Verify bit-exact parity

### Phase 2: Fused Attention (2-3 days)
1. Combine gqa + softmax + vadd into one kernel
2. Implement in attn_fused.ptx
3. Update multi_forward_host.c
4. Benchmark decode performance

### Phase 3: Prototype Batched Prefill (3-5 days)
1. Design kernel for N concurrent tokens
2. Implement matmul_q8_batched.ptx (M×N output)
3. Adjust KV cache layout (batch-major)
4. Test on 32-token prefill
5. Measure throughput (target: 300+ tok/s)

---

## 4. Benchmarking Plan

| Kernel | Current | Expected | Target |
|---|---|---|---|
| Decode (1 token) | 6.7 tok/s | 12–15 tok/s | 20+ tok/s |
| Prefill (32 tokens) | 3000+ tok/s (data) | 5000+ tok/s | 10000+ tok/s |

**Methodology**:
- Measure kernel launch time (via `cuEventRecord`)
- Profile VRAM bandwidth vs peak (compute memory efficiency)
- Compare token IDs vs current engine (verify correctness)

---

## 5. Files to Create/Modify

**New Files**:
- `00-engine/spike-sm120/matmul_q8_add.ptx` (fused matmul + residual)
- `00-engine/spike-sm120/attn_fused.ptx` (fused attention)
- `00-engine/spike-sm120/full_forward_fused.c` (harness for fused kernels)
- `00-engine/spike-sm120/bench_fused.py` (benchmark script)

**Modify**:
- `full_forward_host.c` → add fused kernel path (optional)
- `gpu_generate_host.c` → test with fused kernels

---

## 6. Success Criteria

✅ **Phase 1 (Q8 Fused)**:
- Kernel compiles cleanly
- Bit-exact parity with current matmul_q8 + vadd
- 10–20% speedup in forward pass

✅ **Phase 2 (Attention Fused)**:
- Attention output matches current path
- Decode throughput: 10–15 tok/s

✅ **Phase 3 (Batched Prefill)**:
- Prefill kernels compile and run
- Multi-token latency measured
- Path towards 1000+ tok/s prefill

---

## Next Steps
1. Start with PTX kernel analysis (read matmul_q8.ptx, vadd.ptx)
2. Design fused kernel signature (inputs, outputs, shared memory)
3. Implement prototype matmul_q8_add.ptx
4. Test on RTX 5060 Ti, benchmark

