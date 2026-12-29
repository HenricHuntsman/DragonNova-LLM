# DragonNova-LLM verification

## 29 December 2026

See the [2027 readiness review](docs/2027-READINESS.md) for the pinned baseline, locally executed host tests, historical GitHub workflow outcomes, and still-pending native and hardware checks.

## 20 December 2026

At commit `6d05707a`, [CI](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50546863768), [CPU tests](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50546863682), [model export](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50546863757), [CodeQL](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50546863742) and [QEMU boot and generation](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50546863717) passed.

The later [extended suite](00-engine/spike-sm120/test/README.md) passed 19 host checks. A CPU stand-in exercised the seven numerical groups and rejected injected NaNs. Injected failures in each of the three runner stages stopped execution and preserved the exit code. These checks cover the harness. A fresh SM120 hardware run is still required.

## Historical comparison with `alesha-pro/llm.asm`

Audited 6 Dec 2026 against upstream HEAD `ac8685a`
("00-engine: RTX 5090 (SM120) on the Linux-static path (#132)").

### 1. Differential (file-level)

| Module | Result |
|---|---|
| `03-minigpt-train/` | **byte-identical** |
| `04-ring1-kernel-surgeon/` | **byte-identical** |
| `05-ebpf-jev/` | **byte-identical** |
| `tests/`, `assets/` | **byte-identical** |
| `shared/` | 2 differ, +1 upstream-only, +1 ours-only |
| `01-qwen3-inference/` | 1 differ (rebrand string only) |
| `02-baremetal-os/` | 3 differ (our ember/gold theme + logo) |
| `06-zero-app-os/` | 2 differ (rebrand) |
| `scripts/` | 1 differ, +2 ours-only (`fetch-model.sh`) |

#### Our intentional changes (sound)
- `01/main.asm`: banner string `asm-llm` → `DragonNova-LLM` (cosmetic).
- `02/fbcon.asm`, `02/kernel.asm`: ember/gold 16-colour framebuffer theme + ASCII logo.
- `06/*`, `scripts/verify_os.py`: rebrand + model fetcher.

#### Upstream is AHEAD of us (we lack these)
- **AVX-512 VNNI batched prefill** — `shared/matmul.asm` (`q8b_xc`, `q8r_vnni_range`)
  and `shared/transformer.asm` reference it; our fork predates it.
- **`shared/usb/` refactor** — upstream split `usb2ps2.asm` into a `shared/usb/`
  directory; we still carry the single-file `usb2ps2.asm`.
- **SM120 on the Linux-static path (#132)** — upstream added SM120 to their static
  `/dev/nvidia*` engine (QMD-based).

#### We are AHEAD of upstream
- **From-scratch SM120 PTX GPU path** (`00-engine/spike-sm120/`) — 11 hand-written
  kernels via `ptxas-blackwell`, bit-exact full forward + autoregressive generation.
  Upstream's SM120 is the static/QMD path, not a from-scratch PTX kernel suite.

### 2. Upstream's own tests, run against OUR build

| Upstream test | Result |
|---|---|
| `scripts/test_math.py` | **ALL PASS** (< 1e-6) |
| `make test-q4` (`test_q4.py`) | **ALL PASS** (rel ~1e-7, bit-exact split) |
| `scripts/test_inference_cli.py` | **6/6 OK** |
| `scripts/test_pretok.py` | **OK** (2/2) |
| `scripts/test_long_prompt.py` | **0 failures** (20000-byte prompts) |
| `scripts/check_isa.py` (avx1) | flags AVX2 — expected: our default build is AVX2, not `AVX1=1` |

Not runnable here (need extra infra): `verify_ref.py` (PyTorch `--ref-dir`),
`test_model_check.py` (fixtures), `test_export.py` (`--work`).

### 3. Verdict

Our fork is a **sound, functionally-equivalent derivative**: the entire CPU core
(03/04/05/tests/assets) is byte-identical to upstream, and upstream's own math,
Q4, CLI, tokenizer and long-prompt suites pass against our binaries. The only
divergences are (a) our intentional rebrand/theme and (b) upstream CPU optimisations
we have not yet pulled (VNNI prefill, usb refactor). Our unique contribution — the
from-scratch SM120 PTX GPU path — is not present upstream.
