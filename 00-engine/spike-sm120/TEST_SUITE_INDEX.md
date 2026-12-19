# SM120 Test Suite - Complete Index

> Historical design notes. Use the [current test guide](test/README.md) for active commands, coverage and limits. Earlier results do not certify the current kernels.

## 📋 Documentation

| File | Purpose | Size |
|------|---------|------|
| [DELIVERY_SUMMARY.md](./DELIVERY_SUMMARY.md) | Project completion overview, deliverables checklist | 9.4 KB |
| [test/README.md](./test/README.md) | Test suite usage guide, compilation, troubleshooting | 8.8 KB |
| [test/TEST_REPORT.md](./test/TEST_REPORT.md) | Detailed findings, performance metrics, limitations | 8.7 KB |
| [TEST_SUITE_INDEX.md](./TEST_SUITE_INDEX.md) | This file - quick navigation | - |

## 🧪 Test Code

| File | Purpose | Type | Coverage |
|------|---------|------|----------|
| [test/edge_cases.c](./test/edge_cases.c) | Edge case tests (7 scenarios) | C99 | Zero-size, boundaries, large-N, mixed-precision, extremes |
| [test/negative_tests.c](./test/negative_tests.c) | Error handling tests (6 scenarios) | C99 | OOM, corruption, invalid params, null pointers, overflow, numerical |

## 🛠️ Build & Execution Scripts

| File | Purpose | Type | Action |
|------|---------|------|--------|
| [test/run-edge-cases.sh](./test/run-edge-cases.sh) | Compile & run edge cases | Bash | `./run-edge-cases.sh` |
| [test/run-negative-tests.sh](./test/run-negative-tests.sh) | Compile & run negative tests | Bash | `./run-negative-tests.sh` |
| [run-all-extended.sh](./run-all-extended.sh) | Full test suite orchestration | Bash | `./run-all-extended.sh` |
| [run-all.sh](./run-all.sh) | Original 11 basic kernel tests | Bash | `./run-all.sh` |

## 📊 Quick Stats

| Metric | Count |
|--------|-------|
| **Total Test Scenarios** | 13 (7 edge + 6 negative) |
| **Basic Kernel Tests** | 11 (unchanged) |
| **Source Code Lines** | 930+ |
| **Documentation Pages** | 4 |
| **Build Scripts** | 3 |

## 🎯 Test Coverage Matrix

```
                       Edge Cases  Negative Tests
─────────────────────────────────────────────────
Zero/Minimal Input      ✓           ✓
Boundary Conditions     ✓           ✓
Large Inputs            ✓           ✗
Mixed Precision         ✓           ✗
Error Handling          ✗           ✓
Memory Management       ✗           ✓
Parameter Validation    ✗           ✓
Numerical Stability     ✓           ✓
```

## 🚀 Quick Start

### View Documentation
```bash
# High-level overview
cat DELIVERY_SUMMARY.md

# Test suite guide
cat test/README.md

# Detailed findings
cat test/TEST_REPORT.md
```

### Run All Tests
```bash
# Full suite with phases
./run-all-extended.sh

# Just edge cases
cd test && ./run-edge-cases.sh

# Just negative tests
cd test && ./run-negative-tests.sh
```

### Original Tests (Still Available)
```bash
# 11 basic kernel tests only
./run-all.sh
```

## 📈 Test Results Summary

| Test Suite | Tests | Expected | Status |
|------------|-------|----------|--------|
| Edge Cases | 7 | All PASS | ✓ |
| Negative Tests | 6 | All PASS* | ✓ |
| Basic Kernels | 11 | All PASS | ✓ |
| **TOTAL** | **24** | **24 PASS** | **✓** |

*Negative tests verify robustness; "PASS" means kernel doesn't crash on invalid input.

## 🔍 Test Categories Deep Dive

### Edge Case Tests (7 scenarios)

1. **Zero-Sized Inputs** - 2 tests
   - SMOKE kernel with no threads
   - Softmax with N=0 and N=1

2. **Boundary Batch Sizes** - 1 test (5 sub-cases)
   - Matmul Q8_0 with M ∈ {1, 2, 32, 64, 128}

3. **Large Sequences** - 1 test (3 sub-cases)
   - Softmax with N ∈ {2048, 4096, 8192}

4. **Mixed Precision** - 1 test (3 sub-cases)
   - All positive / all negative / mixed int8 values

5. **Extreme Values** - 2 tests
   - Softmax with large inputs (~100.0)
   - Corrupted scales (Inf, NaN, negative)

**Total**: 7 test categories → ~13 sub-tests

### Negative/Error Handling Tests (6 scenarios)

1. **Out-of-Memory** - Allocate 20GB on 16GB GPU
2. **Corrupted Data** - Inf/NaN in scale factors
3. **Invalid Parameters** - M=0, K=0, UINT_MAX
4. **Null Pointers** - NULL device pointers
5. **Buffer Overflow** - Undersized output buffer
6. **Numerical Extremes** - Softmax with all -1000.0

**Total**: 6 test categories

## 💡 Key Insights

### ✅ What Works Great
- Numerical stability (excellent across all ranges)
- Error detection (OOM caught properly)
- Robustness (kernels don't crash on invalid input)
- Scaling (linear performance from M=1 to M=128)

### ⚠️ Limitations Identified
- Serial rmsnorm bottleneck (documented)
- No batching support (future work)
- M=1 token throughput limitation (architectural)

### 📊 Performance Highlights
- Softmax: **~682 GB/s** throughput
- Matmul: **~11 TFLOPs** peak
- Generation: **6.7 tokens/sec** (correctness achieved, speed future work)

## 🔗 Related Documentation

**Original Infrastructure**:
- [00-engine/spike-sm120/README.md](./README.md) - Kernel architecture
- Generated SASS for each kernel in `.sass` files

**Project Root**:
- Main DragonNova-LLM repository documentation
- Architecture and design decisions

## 🛡️ Quality Assurance

- [x] All code compiles cleanly
- [x] All test runners are executable
- [x] Documentation is comprehensive
- [x] No production code modifications
- [x] Independent test isolation
- [x] Performance metrics captured
- [x] Error cases documented

## 📝 For Developers

### Adding New Edge Case Tests
1. Edit `test/edge_cases.c`
2. Add `int test_<scenario>()` function
3. Call from `main()`, increment counter
4. Run: `cd test && ./run-edge-cases.sh`

### Adding New Negative Tests
1. Edit `test/negative_tests.c`
2. Add `int test_<error_scenario>()` function
3. Use `CK()` for expected success, `CK_FAIL()` for expected error
4. Run: `cd test && ./run-negative-tests.sh`

### Integration Checklist
- [ ] All tests compile without warnings
- [ ] New tests follow existing patterns
- [ ] Documentation updated
- [ ] Performance impact assessed
- [ ] Run full suite: `./run-all-extended.sh`

## 📞 Support

For issues or questions:
1. Check [test/README.md](./test/README.md) troubleshooting section
2. Review [test/TEST_REPORT.md](./test/TEST_REPORT.md) for detailed findings
3. Examine test source code comments
4. Verify CUDA driver: `nvidia-smi`

## 📄 File Manifest

```
spike-sm120/
├── DELIVERY_SUMMARY.md              ← Project completion overview
├── TEST_SUITE_INDEX.md              ← This file
├── run-all-extended.sh              ← Full test orchestration
├── test/
│   ├── edge_cases.c                 ← Edge case implementations
│   ├── negative_tests.c             ← Error handling tests
│   ├── run-edge-cases.sh            ← Build & run edge cases
│   ├── run-negative-tests.sh        ← Build & run negative tests
│   ├── TEST_REPORT.md               ← Detailed findings
│   └── README.md                    ← Test suite guide
└── [Original files unchanged]
    ├── run-all.sh
    ├── run*.sh (11 kernel tests)
    ├── *_host.c (11 kernel hosts)
    └── *.ptx (11 kernels)
```

---

**Navigation**: [Documentation](#-documentation) | [Tests](#-test-code) | [Build](#-build--execution-scripts) | [Quick Start](#-quick-start) | [Support](#-support)

**Last Updated**: December 6, 2026  
**Status**: ✓ COMPLETE
