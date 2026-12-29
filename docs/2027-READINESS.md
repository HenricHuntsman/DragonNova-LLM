# 2027 readiness review — 2026-12-29

Status: research preview; this review is not a release certification or a hardware benchmark.

Baseline: public main commit `1222063886826d6c8d7a76e3f0c67d7fe0430c5b` (20 December 2026). The recursive Git tree reported 735 blobs; the audit used a selective, pinned source checkout rather than a complete clone. Native assembly and GPU code were not exhaustively reviewed.

## Changes in this review

- Checkpoint merger: reject duplicate tensor names across shards and duplicate JSON keys; bound the declared header size; reject malformed, negative, reversed, out-of-bounds, overlapping or non-contiguous offsets and unreferenced payload. Preserve atomic publication and existing output on validation failure. Tensor dtype/shape byte-size consistency and concurrent modification of inputs are not fully validated by this change.
- Regression tests exercise duplicate tensor names, malformed shard metadata and oversized headers, without downloading weights.
- CPU CI: run model-independent regression tests; report optional inference as skipped when the model is absent, and fail a timed-out inference when a model is available. Use the actual job status.
- Export CI: run on pull requests, propagate failed commands through tee, verify the actual non-empty synthetic artifact, and report job status instead of the preceding shell command.

## Locally observed results (x86-64, Python 3.12.16)

| Check | Result |
|---|---|
| Merge regression suite | 11 tests passed (baseline 8 passed; new duplicate-name reproducer returned success and invalid output before the patch) |
| Serial status client | 4 tests passed (socketpair simulation; not guest boot) |
| Synthetic Qwen3-8B geometry | 8 checks passed; no real 8B checkpoint used |
| Synthetic exporter | 33 checks passed; native engine loading not run |
| CLI configuration | 49 checks passed |
| SASS codec and hazard tests | 15 passed, 1 skipped (NVDISASM absent) |
| SM120 launch limits | 19 host checks passed; no GPU executed |
| Python syntax / shell syntax / changed YAML parsing | Passed for retrieved sources |

The direct repository clone failed TLS certificate validation, and the local environment did not have NASM, QEMU or NVIDIA tools. Source was fetched via the GitHub connector at the baseline SHA. Full native build, CPU inference, training, serial guest boot, GPU kernels, hardware performance and release packaging were **not** freshly verified locally. No TLS check was disabled. No model weights were uploaded or downloaded.

## Existing GitHub evidence (baseline commit, not the proposed changes)

| Workflow | GitHub result |
|---|---|
| [CI](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50557513150) | success |
| [CPU Build & Test](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50557513177) | success |
| [Model Export Test](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50557513226) | success; the earlier workflow could mask failures |
| [OS Boot Test](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50557513182) | success |
| [CodeQL, 28 December](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/52303573408) | success; a scheduled run on 21 December failed |
| [SM120 GPU workflow](https://github.com/HenricHuntsman/DragonNova-LLM/actions/runs/50557513163) | host syntax success, hardware job cancelled |

## Reproduce locally on Fedora

Use a fresh checkout in a scratch directory. Install the distro packages for NASM, binutils, GCC, make, Python 3, NumPy and QEMU if needed. Keep compatible CUDA driver/toolchain and model artifacts local. No sudo is needed to run the host tests.

```sh
python3 scripts/test_merge_safetensors.py
python3 scripts/test_os_status_client.py
python3 scripts/test_qwen3_8b_geometry.py
python3 scripts/test_export.py --work "$(mktemp -d)"
bash tests/test_config.sh
python3 -B -m unittest discover -s 00-engine/tools/sass-toolchain
(cd 00-engine/spike-sm120 && ./test/run-negative-tests.sh)
```

The configuration suite creates/removes temporary .test* paths in the checkout; run it in a disposable checkout. For the full native path:

```sh
make -j2 all
make check-all
python3 scripts/test_math.py
make test-q4
python3 scripts/test_export.py --work "$(mktemp -d)" --engine build/asm-llm
python3 scripts/test_pretok.py build/asm-llm
python3 scripts/test_long_prompt.py build/asm-llm
make -C 00-engine/runtime/scheduler test
make -C 00-engine/runtime/http-server test
make -C 00-engine/runtime/cli test
```

Run the OS Boot Test workflow or reproduce its documented banner and generation tests separately: guest kernel boot and serial output are distinct evidence. A real SM120 run must use the correct GPU and a local compatible model as documented in the GPU workflow. Do not interpret host launch checks as GPU correctness.

## Release gates still open

- [ ] New commit PR CI passes, including model export and native builds.
- [ ] Review existing draft PR [#2](https://github.com/HenricHuntsman/DragonNova-LLM/pull/2) (KVM reporting) and [#3](https://github.com/HenricHuntsman/DragonNova-LLM/pull/3) (Windows inventory; Windows execution pending).
- [ ] Full source and history secret scan; inspect tracked session/test artifacts for privacy, credentials, and third-party redistribution obligations. A baseline filename-only check did not find common secret-file names; this does not prove the repository is secret-free.
- [ ] Reproduce GPU numerical checks and generation on RTX 5060 Ti SM120, collecting actual driver/toolchain versions; independently validate performance under identical model and settings.
- [ ] Verify QEMU guest boot and serial generation, then UEFI separately.
- [ ] Validate release build and checksums on clean install; preserve upstream MIT attribution.
- [ ] Publish only measured results; no claim of all bugs fixed or production readiness.
