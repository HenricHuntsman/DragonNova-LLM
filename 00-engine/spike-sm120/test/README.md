# SM120 test guide

Run the commands below from the repository root. Each launcher changes to its own directory and returns a nonzero status on failure.

| Command | Requirements | Coverage |
| --- | --- | --- |
| `./00-engine/spike-sm120/test/run-negative-tests.sh` | C11 compiler | 19 host checks for dimensions, buffer capacity and missing pointers |
| `./00-engine/spike-sm120/test/run-edge-cases.sh` | SM120 GPU and [CUDA tools](../../../CUDA_SETUP.md) | Seven numerical groups using smoke, Q8 matrix multiplication and softmax |
| `./00-engine/spike-sm120/run-all.sh` | GPU, toolchain and local model | Eleven kernel checks, single-token and multi-token forward passes, then generation |
| `./00-engine/spike-sm120/run-all-extended.sh` | Same as the core suite | Host limits, GPU edge cases and the core suite in order |

## What the checks establish

The [host suite](negative_tests.c) exercises the [launch limits](launch_limits.h) used by the numerical test harness. It checks that a valid shape is accepted and rejects invalid shapes before GPU dispatch. It makes no device allocations. It does not test the driver's response to an out-of-memory condition or validate the production engine.

The [GPU harness](edge_cases.c) builds fresh cubins in a temporary directory. It checks one smoke thread, minimal matrix multiplication, single-element softmax, power-of-two row counts, long softmax rows, mixed signs and extreme inputs. Non-finite error metrics fail the comparison. The zero-length softmax case stays on the host because the kernel reads the first element before checking the length.

## Reading results

A passing host check leaves hardware execution unverified. GitHub runs host checks on Linux and requests a separate SM120 runner for the core suite on main. Run the extended suite locally to include the GPU edge cases. Record the commit, GPU, driver, assembler and model when sharing a measurement.

See [workflow details](../../../.github/workflows/README.md) and the [historical test report](TEST_REPORT.md).
