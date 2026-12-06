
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
