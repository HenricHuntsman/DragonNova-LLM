# Run DragonNova’s SM120 tests

Start from the repository root. The [host checks](00-engine/spike-sm120/test/README.md) require Bash and a C11 compiler. They work without an NVIDIA device.

```bash
./00-engine/spike-sm120/test/run-negative-tests.sh
```

## Check the hardware and tools

For device tests, use a Linux host with a compatible NVIDIA driver, an SM120 device visible as device 0, GCC, CUDA driver headers and a linkable `libcuda`. The [toolchain script](00-engine/spike-sm120/toolchain.sh) looks for Triton's NVIDIA backend in the active Python environment, then for a CUDA installation under `CUDA_HOME` or `/usr/local/cuda`.

```bash
(
  set -euo pipefail
  nvidia-smi --query-gpu=name,compute_cap,memory.total --format=csv,noheader
  cd 00-engine/spike-sm120
  source ./toolchain.sh
  "$PTXAS" --version
  "$TRITON_BIN/cuobjdump" --version
  command -v gcc
)
```

Check for compute capability `12.0` on the first device. If discovery selects the wrong installation, set both `TRITON_BIN` and `TRITON_INC` to the bin and include directories. The assembler must accept `-arch=sm_120` and the include directory must contain `cuda.h`.

## Run device tests

The numerical edge cases run without model weights.

```bash
./00-engine/spike-sm120/test/run-edge-cases.sh
```

For the full run, supply a Qwen3-0.6B Q8_0 ASMBIN file. Set `MODEL` to its absolute path if you keep it outside the checkout.

```bash
export MODEL="${MODEL:-$PWD/models/qwen3-0.6b-q8_0.asmbin}"
test -s "$MODEL" && ./00-engine/spike-sm120/run-all-extended.sh
```

The [hardware workflow](.github/workflows/gpu-tests.yml) uses the repository variable `SM120_MODEL_PATH` for the local model on a self-hosted runner. A queued job has no hardware result. See [verification notes](VERIFICATION.md) for recorded checks.
