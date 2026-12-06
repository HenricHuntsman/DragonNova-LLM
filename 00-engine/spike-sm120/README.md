
## Multi-token forward (KV cache + per-position RoPE + causal)
`multi_forward_host.c` / `run-multi-forward.sh` reuse the verified M=1 kernels in a
host loop over positions with a **persistent per-layer KV cache** and per-position
RoPE. Causal attention falls out of `gqa(S=pos+1)` over `cache[0..pos]`.

Verified vs the CPU engine (`asm-llm`):
- tokens `0 1 2`       -> GPU FINAL 16  == engine GEN 16
- tokens `9707 1 2 3`  -> GPU FINAL 16  == engine GEN 16
- pos 0 matches single-token `full_forward` exactly (9707 -> 21806, 0 -> 9)

Run: `TOKS="9707 1 2 3" ./run-multi-forward.sh`

## Autoregressive greedy generation (text on the GPU)
`gpu_generate_host.c` / `run-generate.sh` keep all 28 layers' weights **resident**
on the GPU, run every layer per position (KV cache slot = pos, per-pos RoPE, causal
`gqa(S=pos+1)`), argmax the tied-embedding LM head, and feed the token back.

Verified bit-exact vs `asm-llm` greedy (prompt `9707 1 2 3`):
- engine: `16,198,13874,19324,1986,2038,686,2550`
- GPU:   prefill next `16`, then `198 13874 19324 1986 2038 686 2550` (identical)

Run: `GEN=8 PROMPT_TOKS="9707 1 2 3" ./run-generate.sh`

## Text-in / text-out GPU chat
`gpu-chat` (wrapping `gpu_chat.py`) is the full pipeline on the RTX 5060 Ti:
tokenize (`asm-llm --pretok`) -> autoregressive GPU generate (`gpu_generate_host`)
-> detokenize (`tok_raw` from the `.asmbin` blob). Output is coherent and the
generated ids are bit-exact with the CPU engine.

```
./gpu-chat "The capital of France is"
# gpu> . The capital of France is also the capital of the Republic of France...
./gpu-chat "def add(a, b):"
# gpu>
# def subtract(a, b):
#     return a -
```
Run with no argument for an interactive loop. `GEN=N` sets tokens (default 24).

## Measured benchmarks (this machine, 6 Dec 2026)
CPU decode (Ryzen 5 5600XT, Qwen3-0.6B Q8_0, 128 tok):
  threads 1=43.2  2=61.6  4=60.9  6=57.9  8=56.3  12=51.4 tok/s  (best 2T)
GPU SM120 generation (RTX 5060 Ti): ~6.7 tok/s marginal — CORRECTNESS milestone,
  not yet a speed win. The LM head now runs on the GPU (transposed embT + f32mat,
  M=1, host argmax over 151936 floats) but that was NOT the bottleneck: the 28-layer
  M=1 forward dominates (~196 tiny kernel launches/token, memory-bound). Real
  speedups need fused/batched matmul kernels (future work).
Numerical tests: scripts/test_math.py ALL PASS (<1e-6); make test-q4 ALL PASS.

## Sampling (temperature / top-k)
`gpu_generate_host` supports `TEMP` (0 = greedy, default) and `TOPK` (0 = off):
```
TEMP=0.8 ./gpu-chat "Once upon a time"     # sampled
TEMP=0.8 TOPK=20 ./gpu-chat "..."          # top-20 then sample
```
Greedy (TEMP=0) stays bit-exact with the CPU engine; sampling is reproducible
(fixed RNG seed) so runs are deterministic.

## Failed experiment: row-major `matvec` (kept for reference)
`matvec.ptx` computes `out[n]=dot(A,B[n,:])` with row-major B, on the theory that
f32mat's `B[k*N+n]` was cache-hostile. Measured: **no win** — f32mat is already
coalesced across the `n` dimension (threads read contiguous `B[k*N+n]`) and hits
~327 GB/s on the 620 MB LM head (1.9 ms). `matvec` is 2.7x slower there (5.1 ms,
uncoalesced `n`). Correctness matches (3.8e-6) but it is not integrated. The real
decode bottleneck is the M=1 memory-bound 28-layer forward, not the matmul layout;
a genuine speedup needs batched/fused kernels (future work).

## GPU speed: the REAL bottleneck (measured)
Batching the per-head norm/rope launches (16+16+8 -> 1+1) gave **no speedup**
(20.05s vs 19.63s for 128 tokens) and was reverted — launch overhead is NOT the
limit. The actual killer is the **single-threaded `rmsnorm`**: one thread loops
all N (1024) elements with dependent loads (~300us latency each). Two per layer
x 28 = ~17ms/token just in serial norm latency. A genuine speedup needs a
**parallel rmsnorm** (256 threads/block + warp reduction) and parallel gqa — the
next real engineering step. The M=1 matmuls are already near bandwidth; the
serial elementwise kernels dominate.

## Parallel rmsnorm attempt (also no win, reverted)
A parallel `rmsnorm_par` (1024 threads + block reduction, replacing the serial
1-thread norm) was implemented and integrated. It was **buggy** (wrong tokens) and
gave **no speedup** (20.02s vs 19.69s / 128 tok) — so serial rmsnorm was NOT the
bottleneck either. Combined with the matvec and batched-norm results, the ~160ms/token
is dominated by M=1 memory latency across ~476 small kernels/token, not any single
kernel. A real speedup needs profiler-guided fusion (CUDA-graph-style launch batching
+ fused epilogues), which is research-grade future work. The GPU path remains a
correctness showcase; CPU (60 tok/s) and Ollama (100 tok/s) are the practical engines.
