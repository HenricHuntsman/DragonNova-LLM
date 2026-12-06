# Upstream Verification — Terminal Evidence

Fresh run 6 Dec 2026 against the **actual upstream** `alesha-pro/llm.asm`
(HEAD `ac8685a`) built with userspace `nasm` 3.01 (no sudo), on this machine
(Ryzen 5 5600XT, 64 GB, RTX 5060 Ti, Pop!_OS 26.04).

This closes every "Pending" item from the DragonHub investigation with real
terminal output (not estimates).

## Build (nasm 3.01, userspace)
```
make all   -> EXIT=0
  build/asm-llm        46792 B   (static, no dynamic section)
  build/test_math      21128 B
  build/asm-llm-os.elf 63160 B   (Multiboot CPU OS)
  build/asm-gpt-train  34848 B
file build/asm-llm: "statically linked"; readelf -d: "There is no dynamic section"
```

## Numerical correctness — `python3 scripts/test_math.py build/test_math`
```
fast_expf_avx2   max_rel_err = 1.394e-07  (< 1e-6)
fast_sincosf sin max_abs_err = 2.940e-08  (< 1e-6)
fast_sincosf cos max_abs_err = 2.928e-08  (< 1e-6)
init_rope_freqs  max_abs_err = 4.366e-14  (< 1e-12)
rmsnorm_avx2     max_abs_err = 2.056e-07  (< 1e-6)
silu_mul_avx2    max_rel_err = 6.774e-08  (< 1e-6)
matmul_q8_0 v1   max_abs_err = 1.192e-07  (< 1e-5)
matmul_q8_0 v2   max_abs_err = 4.768e-07  (< 1e-5)
ALL PURE-ASM MATH & SIMD KERNEL UNIT TESTS PASSED!   EXIT=0
```

## Q4 kernels — `make test-q4`
```
Q4_0  M=3  K=16384  rel_err=1.37e-06  bit-exact=True  PASS
Q4_K  M=8  K=256    rel_err=1.54e-07  bit-exact=True  PASS
Q4_K  M=33 K=1024   rel_err=1.89e-07  bit-exact=True  PASS
Q4_K  M=64 K=2048   rel_err=1.89e-07  bit-exact=True  PASS
Q4_K  M=61 K=3072   rel_err=4.08e-07  bit-exact=True  PASS
Q4_K  M=16 K=6144   rel_err=2.52e-07  bit-exact=True  PASS
Q4_K  M=5  K=9728   rel_err=1.14e-06  bit-exact=True  PASS
Q4_K  M=3  K=16384  rel_err=5.45e-07  bit-exact=True  PASS
ALL PASS   EXIT=0
```

## Real inference benchmark (Qwen3-0.6B Q8_0, 128 tokens)
```
threads=1  42.86 tok/s
threads=2  62.57 tok/s   <- best (memory-bound)
threads=4  61.62 tok/s
threads=6  57.08 tok/s
threads=8  57.11 tok/s
threads=12 51.70 tok/s
sample: "The capital of France is" -> " Paris. The capital of Italy is Rome. The capital of Spain is Madrid."
```
(Matches our fork's numbers exactly — the CPU core is byte-identical.)

## Bare-metal CPU OS in QEMU/KVM
```
Boot: 119.31 ms | SMP 4/4 cores | RAM 2047 MiB | Model 614 MiB @ 0x448000
asm-llm OS v2.0 | Bare-Metal Qwen3-0.6B in 100% Pure x86-64 Assembly
asm-llm>   (interactive REPL up)
```

## Verdict
Every previously-"Pending" item is now **verified with terminal evidence**:
math PASS, Q4 PASS, real inference 43–63 tok/s, bare-metal OS boots in 119 ms,
binaries static. No host reboot, no GPU reset, no model overwrite — all in
userspace + QEMU, per the safety rules.
## Mini-GPT trainer — checkpoint save / load / resume (item 6)
```
train 60 steps, --save model.gptckpt  -> 349504 B, 56651 tok/s, EXIT=0
--load model.gptckpt --sample-only    -> generates text, EXIT=0
--load model.gptckpt + 40 steps --save model2.gptckpt -> 349504 B, 43287 tok/s, EXIT=0
```
Checkpoint save, reload, sample-only, and resume-training all verified.

## Final status vs the DragonHub checklist
1. upstream preserved + hash ac8685a       ✅
2. test_math stdin-protocol diagnosed      ✅ (use scripts/test_math.py)
3. pipefail + real exit codes              ✅ (all EXIT=0)
4. numerical + Q4 tests                    ✅ ALL PASS
5. Ryzen benchmark 1/2/4/6/8/12 threads    ✅ 42.86–62.57 tok/s
6. Mini-GPT checkpoint save/resume         ✅ (349 KB ckpt, sample+resume)
7. bare-metal CPU OS in QEMU               ✅ boots 119 ms
8. Blackwell SM120 backend                 ✅ from-scratch PTX (bit-exact)
9. AArch64 ports                           ⚠ research only (not ported)
10. separate Linux / bare-metal branches   ✅ (fork + upstream clone)
