# DragonNova-LLM GitHub Actions Workflows

This directory contains automated CI/CD workflows for the DragonNova-LLM project.

## Workflows Overview

### 1. **cpu-build-test.yml** ⚙️
**CPU Build & Test** (Primary CI)

- **Trigger**: Push to `main`, Pull Requests
- **Matrix**: Ubuntu 22.04 and 24.04 (latest)
- **Toolchain**: nasm, binutils
- **Build**: `make all` (phases 1–3: CPU engine, bare-metal OS, trainer)
- **Tests**:
  - `test_math.py` — Math kernel unit tests (expf, sincosf, rmsnorm, silu_mul)
  - `make test-q4` — Q4 matmul kernels vs NumPy reference
  - Quick inference test (5 tokens, if model cached)
- **Artifacts**:
  - build/asm-llm (CPU engine)
  - build/asm-llm-os.elf (bare-metal kernel)
  - build/asm-gpt-train (trainer)
  - 06-zero-app-os/build/zero-app-os.elf (Phase 6)
- **Verification**:
  - Multiboot header validation (grub-file)
  - `make check-all` (build checks for all phases)
- **Timeout**: 20 minutes (10 min build + tests)

---

### 2. **os-boot-test.yml** 🖥️
**QEMU OS Boot Test**

- **Trigger**: Push to `main`, Pull Requests
- **Host**: ubuntu-latest (with KVM support)
- **Toolchain**: nasm, qemu-system-x86, Python
- **Build**: `make os` (bare-metal kernel)
- **Tests**:
  - **Banner test**: Verify OS boots, banner appears (Qwen3-0.6B Q8_0)
  - **Generation test**: Send `/help` command, verify REPL responds
  - **Serial output capture**: For debugging failed boots
- **Configuration**:
  - RAM: 2G
  - SMP: auto (via QEMU default or Makefile)
  - Accel: KVM (falls back to TCG if unavailable)
  - CPU flags check: AVX2, FMA, F16C required
- **Model**: Qwen3-0.6B Q8_0 (cached from previous run or downloaded)
- **Timeout**: 30 seconds per boot test, 15 min job
- **Artifacts**: Serial logs on failure

---

### 3. GPU Kernel Tests (SM120)

Pull requests run Bash syntax checks and the CPU-only launch validation suite on GitHub-hosted Linux. Pushes to main and manual dispatches on main also request a self-hosted runner with the labels `gpu` and `sm120`. The hardware job stays queued until a matching runner accepts it. The 30-minute timeout starts after dispatch to the runner.

Use a dedicated runner with an SM120 GPU as the first visible device, the NVIDIA driver, GCC, CUDA headers and SM120-capable tools. The launchers look for Triton in the active Python environment or use `CUDA_HOME`. Override the bin and include directories with `TRITON_BIN` and `TRITON_INC`. The smoke test also needs cuobjdump.

Set the repository variable `SM120_MODEL_PATH` to the absolute path of a local Qwen3-0.6B Q8_0 ASMBIN file outside the checkout. The workflow does not install drivers, packages or model weights.

To run locally, set `MODEL` to the absolute weights path and run `bash 00-engine/spike-sm120/run-all.sh`. The suite checks eleven launcher exits and output markers, then exercises forward passes and generation. A reported error metric alone does not establish numerical parity. Inspect the kernel log for the actual measurements.

---

### 4. **model-export-test.yml** 📦
**Model Export Validation**

- **Trigger**: Push to `main` only
- **Host**: ubuntu-latest
- **Toolchain**: nasm, binutils, Python 3
- **Build**: `make all` (CPU engine needed for export)
- **Tests**:
  - `test_qwen3_8b_geometry.py` — Shape/stride contract validation
  - `test_export.py` — Export single file vs shards, tied/untied heads
  - `test_pretok.py` — Pretokenization (reference tokenizer vs BPE)
  - `test_long_prompt.py` — Long prompts (>8192 tokens)
- **Verification**:
  - .asmbin format produced
  - Export consistency across model splits
  - Quick inference validation on exported model
- **Artifacts**: Export logs, test outputs
- **Timeout**: 20 minutes

---

### 5. **release-draft.yml** 🏷️
**Release & Distribution Build**

- **Trigger**: Git tag push (v*.*)
- **Host**: ubuntu-latest
- **Build**: `make all` (all phases)
- **Verification**: `make check-all`
- **Distribution**: `make dist`
  - Creates: `dragonnova-X.Y.Z-x86_64.tar.gz`
  - Contents: bin/, lib/, share/ (man, bash-completion, zsh-completion)
  - Includes: asm-llm, asm-llm-os.elf, asm-gpt-train, CLI wrapper
  - Documentation: README, LICENSE, CONTRIBUTING
- **Release**:
  - Uploads all artifacts to GitHub Release
  - SHA256 checksums (.sha256 file)
  - Generates release notes with installation instructions
  - Binaries: asm-llm, asm-llm-os.elf, asm-gpt-train
- **Permissions**: `contents: write` (create releases)
- **Timeout**: 30 minutes

---

## Workflow Characteristics

| Workflow | Trigger | Matrix | Timeout | Status |
|----------|---------|--------|---------|--------|
| cpu-build-test | push/PR | Ubuntu 22.04, 24.04 | 20 min | ✓ Required |
| os-boot-test | push/PR | ubuntu-latest | 15 min | ✓ Required |
| gpu-tests | push to main or manual on main, host checks on PRs | self-hosted SM120 | 30 min | Requires a matching runner |
| model-export-test | push only | ubuntu-latest | 20 min | ✓ Required |
| release-draft | tag (v*.*) | ubuntu-latest | 30 min | 🏷️ On-demand |

---

## Running Locally

### Test a Single Workflow

```bash
# CPU build (fastest):
make all
make test-math
make test-q4

# OS boot:
make os
# Then use scripts/test_qemu_boot.py

# Export:
python3 scripts/test_export.py --work /tmp/export-test --engine build/asm-llm

# GPU (requires SM120):
cd 00-engine/spike-sm120
./run-all.sh
```

### Manual Workflow Dispatch

For the **smoke** job in `ci.yml`, you can manually trigger with options:

```bash
gh workflow run ci.yml -f run_1_7b=true
```

This downloads and tests Qwen3-1.7B (adds ~4 GB per job).

---

## Debugging Failed Workflows

### CPU Build Failure
```bash
make clean
make all 2>&1 | tee build/make-all.log
make check-all
```

### OS Boot Failure
```bash
make os
python3 scripts/test_qemu_boot.py banner --accel kvm \
  --model models/qwen3-0.6b-q8_0.asmbin --ram 2G \
  --expect-model "Qwen3-0.6B" --log /tmp/boot.log

# Check serial output:
cat /tmp/boot.log
```

### GPU Kernel Failure
```bash
cd 00-engine/spike-sm120
# Run individual test:
./run-matmul.sh
./run-q8block.sh
# Check compute capability:
nvidia-smi --query-gpu=compute_cap --format=csv,noheader
```

### Export Test Failure
```bash
python3 scripts/test_export.py --work /tmp/export-test --engine build/asm-llm --verbose
python3 scripts/test_qwen3_8b_geometry.py
```

---

## Environment Setup

### GitHub Actions Runners

**Standard (ubuntu-latest, ubuntu-22.04)**:
- Already have nasm, binutils, qemu-system-x86, Python 3
- KVM available
- CPU flags (AVX2, FMA, F16C) checked in workflow

**Self-Hosted (SM120 GPU)**:

Required setup on self-hosted runner:

```bash
# 1. Select an assembler supporting sm_120 and matching CUDA driver headers
# 2. Install dependencies
sudo apt-get install -y build-essential python3-dev python3-numpy

# 3. Register with GitHub
# Actions > Runners > Add self-hosted
# Tag it: gpu, sm120

# 4. Verify SM120 GPU
nvidia-smi --query-gpu=compute_cap --format=csv,noheader
# Output should be: 12.0 or similar (120)
```

---

## Key Features

✓ **Fast-fail**: Concurrency groups prevent duplicate runs  
✓ **Caching**: Model caching reduces download time  
✓ **Multi-platform**: CPU tests on Ubuntu 22.04 and 24.04  
GPU hardware tests require an available SM120 runner.
✓ **Comprehensive**: Build + unit tests + integration tests + export validation  
✓ **Release-ready**: One-command distribution builds with checksums  

---

## Maintenance

### Adding a New Test

1. Add the test script to `scripts/`
2. Create or update the workflow YAML
3. Add `run:` command to call it
4. Update this README

### Updating Timeouts

If a job regularly times out:
```yaml
timeout-minutes: 30  # increase from 20
```

### Changing Matrix

To add more Ubuntu versions:
```yaml
matrix:
  include:
    - os: "Ubuntu 20.04"
      runner: ubuntu-20.04
    - os: "Ubuntu 24.04"
      runner: ubuntu-latest
```

---

## See Also

- **docs/ARCHITECTURE.md** – System design
- **docs/cpu.md** – CPU engine details
- **docs/os.md** – Bare-metal OS and QEMU
- **docs/gpu.md** – GPU setup
- **CONTRIBUTING.md** – Development guide
- **.github/workflows/ci.yml** – Original CI (kept for compatibility)
