# Export Weights Quick Reference

## Supported Models

| Model | HF Repo | Size | Arch | Status |
|-------|---------|------|------|--------|
| **Qwen3-0.6B** | `Qwen/Qwen3-0.6B` | 1.2GB | ✅ | Fully tested |
| Qwen3-1.7B | `Qwen/Qwen3-1.7B` | 3.3GB | ✅ | Expected working |
| Qwen3-4B | `Qwen/Qwen3-4B` | 7.8GB | ✅ | Expected working |
| Qwen3-8B | `Qwen/Qwen3-8B` | 15.5GB | ✅ | Expected working (untied head) |
| Qwen3.5-2B | `Qwen/Qwen3.5-2B` | 3.2GB | ⚠️ | Needs kernel: MODEL_ARCH=qwen35 |
| ~~Qwen2.5~~ | `Qwen/Qwen2.5-*` | - | ❌ | Not supported (Qwen2 arch) |
| ~~Qwen2~~ | `Qwen/Qwen2-*` | - | ❌ | Not supported |
| ~~LLaMA~~ | `meta-llama/*` | - | ❌ | Not supported |
| ~~TinyLLaMA~~ | `TinyLlama/*` | - | ❌ | Not supported |

## Basic Usage

### Export with Q8_0 (Default, Highest Quality)

```bash
python3 scripts/export_weights.py \
  --model-dir models/qwen3-0.6b \
  --out models/qwen3-0.6b.asmbin \
  --quant q8_0
```

### Export with Q4_0 (Space-Optimized)

```bash
python3 scripts/export_weights.py \
  --model-dir models/qwen3-0.6b \
  --out models/qwen3-0.6b.asmbin \
  --quant q4_0
```

## Command-Line Options

```
--model-dir PATH     Directory with config.json, tokenizer.json, model weights
--out PATH          Output .asmbin file path
--max-seq-len N     Maximum sequence length (default: 4096)
                    Recommended: 512, 2048, or 4096
--quant SCHEME      Quantization: q8_0, q4_0, or q4_k (default: q8_0)
--scale-dtype TYPE  Q8_0 scale precision: fp16 (v2, default) or fp32 (v1 legacy)
--embed-quant TYPE  Embedding/LM head quantization: q8_0 or q4_0
--imatrix FILE      Importance matrix for better Q4 quantization
```

## Performance Expectations

| Model | Q8_0 Size | Q4_0 Size | Export Time | Peak RAM |
|-------|-----------|-----------|-------------|----------|
| Qwen3-0.6B | 614MB | 404MB | ~47s | <1GB |
| Qwen3-1.7B | ~1.7GB | ~900MB | ~120s | <1GB |
| Qwen3-4B | ~4.0GB | ~2.1GB | ~290s | <1GB |

## File Format

**Output:** .asmbin (ASMBIN v2/v3/v4 binary format)
- 128-byte header (magic "ASML")
- 64-byte aligned tensor sections
- Quantized weights + FP32 norms
- Mmap-compatible for direct loading

## Verification

```bash
# Verify export output
python3 scripts/verify_asmbin.py models/qwen3-0.6b.asmbin

# Check dimensions
# Output: dim=1024 hidden=3072 layers=28 heads=16 vocab=8
```

## Inference

```bash
# Load and run inference with exported model
./build/asm-llm models/qwen3-0.6b.asmbin "Hello" 10
```

## Troubleshooting

| Error | Cause | Solution |
|-------|-------|----------|
| "not a Qwen3 dense model" | Wrong model family | Use Qwen3 only |
| "tensor X not found" | Incomplete model | Re-download from HF |
| "shapes outside limits" | Model too large | Use smaller variant |
| "No space left" | Disk full | Clear cache: `rm -rf ~/.cache/huggingface` |

## Test Suite

```bash
# Quick baseline test
python3 tests/test_model_export_v2.py --quick

# Full compatibility matrix
python3 tests/test_model_export_v2.py

# Specific model
python3 tests/test_model_export_v2.py --model qwen3-0.6b

# Detailed logging
python3 tests/test_model_export_v2.py --verbose
```

## Full Documentation

See `EXPORT_COMPATIBILITY_REPORT.md` for:
- Detailed test results
- Architecture support matrix
- Quantization analysis
- Performance benchmarks
- Troubleshooting guide
- CI/CD integration

---

**Last Updated:** 2026-12-06  
**Export Script:** `scripts/export_weights.py`  
**Status:** ✅ Qwen3 models fully supported
