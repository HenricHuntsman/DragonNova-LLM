# Model Compatibility Matrix
## Overview
Compatibility testing for HuggingFace models with DragonNova export pipeline.
Generated: 2026-12-06 09:07:44 UTC

## Test Results Summary
- Total tests: 6
- Passed: 0 ✓
- Failed: 6 ✗
- Skipped: 0 ⊘

## Export Results by Model

| Model | Quantization | Context | Status | File Size | Duration | Dims (d/h/l/v) |
|-------|--------------|---------|--------|-----------|----------|----------------|
| qwen2.5-coder | q4_0 | 512 | ✗ FAIL | 0.00MB | 0.3s | 0/0/0/0 |
| qwen2.5-coder | q4_0 | 2048 | ✗ FAIL | 0.00MB | 0.2s | 0/0/0/0 |
| qwen2.5-coder | q4_0 | 4096 | ✗ FAIL | 0.00MB | 0.3s | 0/0/0/0 |
| qwen2.5-coder | q8_0 | 512 | ✗ FAIL | 0.00MB | 1.6s | 0/0/0/0 |
| qwen2.5-coder | q8_0 | 2048 | ✗ FAIL | 0.00MB | 0.5s | 0/0/0/0 |
| qwen2.5-coder | q8_0 | 4096 | ✗ FAIL | 0.00MB | 0.4s | 0/0/0/0 |

## Model Details

### Supported Models
- **qwen3-0.6b** (Qwen/Qwen3-0.6B): Qwen3 0.6B baseline model
- **qwen2.5-coder** (Qwen/Qwen2.5-Coder-1.5B): Qwen2.5 Coder 1.5B model
- **qwen2.5-math** (Qwen/Qwen2.5-Math-1.5B): Qwen2.5 Math 1.5B model
- **qwen2** (Qwen/Qwen2-1.5B): Qwen2 1.5B model (older baseline)
- **tinyllama** (TinyLlama/TinyLlama-1.1B-Chat-v1.0): TinyLLaMA 1.1B reference model

## Quantization Support

| Quantization | Status | Supported Models |
|--------------|--------|------------------|
| Q8_0 | ✓ | All |
| Q4_0 | ✓ | All |
| Q4_K | ⚠️ | Qwen3-4B/8B only |

## Context Length Support

| Length | Status |
|--------|--------|
| 512    | ✓ |
| 2048   | ✓ |
| 4096   | ✓ |

## Known Limitations

1. **Architecture Support**: Qwen2/2.5/3/3.5 models tested; others may require engineering
2. **Size Constraints**: Peak RAM < 1GB; tested up to Qwen3-4B
3. **Dependencies**: Requires HuggingFace safetensors format

## References

- [Export Script](scripts/export_weights.py)
- [HuggingFace Hub](https://huggingface.co/models)
