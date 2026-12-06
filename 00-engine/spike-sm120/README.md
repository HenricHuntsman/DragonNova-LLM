
## Multi-token forward (KV cache + per-position RoPE + causal)
`multi_forward_host.c` / `run-multi-forward.sh` reuse the verified M=1 kernels in a
host loop over positions with a **persistent per-layer KV cache** and per-position
RoPE. Causal attention falls out of `gqa(S=pos+1)` over `cache[0..pos]`.

Verified vs the CPU engine (`asm-llm`):
- tokens `0 1 2`       -> GPU FINAL 16  == engine GEN 16
- tokens `9707 1 2 3`  -> GPU FINAL 16  == engine GEN 16
- pos 0 matches single-token `full_forward` exactly (9707 -> 21806, 0 -> 9)

Run: `TOKS="9707 1 2 3" ./run-multi-forward.sh`
