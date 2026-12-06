# DragonNova — From-Scratch Rewrite Plan

Goal: a **genuinely new, clean-room implementation** with the same *features* as the
current fork, written so it shares no code with the original `llm.asm` project.

> **Clean-room principle.** Copyright protects *expression*, not *ideas or features*.
> A reimplementation is legitimate if it is written from the *behaviour/specification*
> and does **not** copy the original's code, comments, file layout, or variable names.
> The implementer of each component should work from a written spec + black-box tests,
> **not** from the original source. Keep the two codebases separate; never diff-and-port.

---

## 1. What "the same features" means (the contract to reimplement)

| Feature | Observable behaviour to match |
|---|---|
| CPU inference | Load a Qwen3-0.6B Q8_0/Q4_0/Q4_K model, prompt→generate, ~40–60 tok/s on 6C/12T. |
| Model format | `.asmbin` v2 (dim/hidden/layers/heads/kv/head_dim/vocab/ctx/eps/theta/flags, Q8_0 rows = int8 + fp16 scales). |
| Sampling | greedy + temperature/top-p; `--raw`, `--think`, `--tokens`. |
| Bare-metal OS | Boots in QEMU, banner, SMP, loads model from initrd, interactive chat, `/help /bench /status`. |
| Trainer | Mini-GPT, AdamW, cosine LR, checkpoint save/load/resume, Braille TUI. |
| GPU (Blackwell) | SM120 kernels: rmsnorm, argmax, rope, swiglu, softmax, GQA, f32mat, q8 matmul; full forward + generation. |
| CLI | `run/chat/bench/doctor/models/version`, config + env, man page, completions. |
| Studio | Chat UI, backend select (CPU/Ollama), profiles, history. |

Anything not observable here is free to change.

---

## 2. Target architecture (new, layered)

```
dragonnova/                     (new monorepo)
  core/        engine library   (C, no libc deps beyond libc) — the "contract" layer
    model.*    .asmbin loader + header validation
    tensor.*   minimal tensor/allocator
    kv.*       KV cache
    sample.*   greedy / temp / top-p
    tokenizer.* BPE + pre-tokenizer
  cpu/         x86-64 kernels    (new asm OR C+intrinsics — implementer's choice)
    matmul.*   Q8_0 / Q4_K matvec + batched prefill
    norm.*     rmsnorm, rope, softmax, swiglu
  gpu/         SM120 backend     (PTX + libcuda, clean-room)
    kernels/   *.ptx + host launchers
  os/          bare-metal        (new bootloader + kernel, own design)
  train/       trainer           (new)
  cli/         front-end         (C++ or Rust) — talks to core via a C ABI
  studio/      GUI/TUI           (new)
  tests/       black-box + numeric parity vs a *reference* (NumPy/PyTorch), NOT vs original
```

**Key decision:** pick ONE implementation language per layer and a **stable C ABI** for
`core` so the CLI/Studio/GPU can be replaced independently. Recommended: `core`+`cpu` in
C (portable, fast), `cli` in C++ or Rust, `gpu` in PTX/C, `os` in asm/C.

---

## 3. Component breakdown, deliverables, and milestones

Each component ships with: spec → implementation → black-box tests → numeric parity.

| # | Component | Deliverable | Depends on | Rough effort |
|---|---|---|---|---|
| M0 | Specs & test vectors | Written specs + JSON test vectors (inputs/expected) generated from a *reference* impl (NumPy) | — | 1 week |
| M1 | `core` model loader | Parse `.asmbin` v1/v2/v4, validate, expose tensors | M0 | 1 week |
| M2 | `cpu` kernels | matvec (Q8_0/Q4_K), rmsnorm, rope, softmax, swiglu; parity < 1e-5 | M1 | 2–3 weeks |
| M3 | `core` forward + sampler | full forward, KV cache, greedy/temp/top-p; matches reference logits | M1,M2 | 1–2 weeks |
| M4 | `cli` | run/chat/bench/doctor; man + completions | M3 | 1 week |
| M5 | `train` | Mini-GPT trainer + checkpoint save/load | M2 | 2 weeks |
| M6 | `gpu` SM120 | PTX kernels + host; bit-exact vs `cpu` | M3 | 3–4 weeks |
| M7 | `os` bare-metal | boot, SMP, model load, chat REPL | M1,M3 | 3–4 weeks |
| M8 | `studio` | GUI/TUI front-end over C ABI | M4 | 2 weeks |
| M9 | Packaging & CI | install targets, releases, CI matrix | all | 1 week |

**Total: ~4–6 months** for one focused developer (less if parallelized by layer).

---

## 4. Phased roadmap

- **Phase A (weeks 1–4):** M0–M2. A new `core` + `cpu` that can load the model and do a
  single matvec with numeric parity. *This is the foundation; nothing else is real until
  this passes.*
- **Phase B (weeks 5–8):** M3–M4. End-to-end CPU generation + CLI. First "hello world"
  token stream from the new engine.
- **Phase C (weeks 9–14):** M5–M6. Trainer + GPU backend.
- **Phase D (weeks 15–20):** M7–M8. Bare-metal OS + Studio.
- **Phase E (weeks 21–24):** M9. Packaging, CI, releases.

Each phase ends in a **green, demoable** state — never a big-bang merge.

---

## 5. Verification strategy (independent of the original)

- **Numeric parity** against a *reference* (NumPy/PyTorch), not against the original code.
- **Black-box tests** written from the spec (golden prompt→token vectors).
- **Property tests** (e.g., dequant→requantise round-trips, KV-cache invariance).
- CI matrix: CPU build+test, QEMU OS boot, GPU on an SM120 runner.

---

## 6. Clean-room process (legal hygiene)

1. Write the **spec** from observable behaviour only.
2. A separate person/agent implements **from the spec**, never viewing original source.
3. Keep **no copied files, comments, names, or layout**; run a similarity check before merge.
4. Retain this plan + specs in the repo as evidence of independent derivation.
5. The *old* attributed fork can remain as a reference/regression oracle, clearly marked.

---

## 7. Open decisions (needed before coding)

- Language per layer (recommend C core, C++/Rust CLI).
- Keep `.asmbin` format or define a new one (new format = cleaner break, more work).
- Bare-metal OS: from-scratch bootloader or a minimal existing one (own code either way).
- GPU: PTX (current approach) is fine and clean-room by construction.

---

_This is a plan only — no code has been written. Approve Phase A to begin the clean-room
`core` + `cpu` foundation._