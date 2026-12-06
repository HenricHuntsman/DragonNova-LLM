# Comparative Testing Plan — PTX vs SASS vs llama.cpp

**Date:** 2026-12-06 12:00 UTC  
**Hardware:** RTX 5060 Ti (SM120), 16 GB VRAM  
**Model:** Qwen3-0.6B-Q8_0 (documented baseline)

---

## Overview

This plan details how to build, run, and compare three inference engines:
1. **Our PTX engine** (00-engine/spike-sm120/) — already built and working
2. **Upstream SASS engine** (alesha-pro/llm.asm commit ac8685a0) — to be built
3. **llama.cpp** (optional baseline) — if available

---

## Engine #1: Our PTX Implementation

### Location
`00-engine/spike-sm120/`

### Status
- ✅ **Built:** Yes (included in v2.0-hotfix)
- ✅ **Tested:** 11/11 GPU kernels pass
- ✅ **Working:** Full forward + generation + text I/O

### Binary
```
00-engine/spike-sm120/bin/asm-llm-gpu
```

### Test Command
```bash
cd 00-engine/spike-sm120
export MODEL_PATH=../../models/qwen3-0.6b-q8_0.asmbin
./gpu_chat "What is the capital of France?" < /dev/null > /tmp/ptx_output.log 2>&1
echo "Exit code: $?"
head -20 /tmp/ptx_output.log
```

### Expected Output
```
PTX Engine Output:
  Token count: ~50-100 (10-20 seconds at 6.7 tok/s)
  Text: Coherent English
  Format: [token_id] [token_id] ... [text]
  Memory usage: ~2.8 GB peak
  Status: ✅ WORKING
```

### Metrics to Record
```
PTX Results:
  Binary: asm-llm-gpu (ours)
  Build commit: 4df39eb (v2.0-hotfix)
  First token (ID): [number]
  Next 10 tokens: [numbers]
  Total tokens: [count]
  Execution time: [seconds]
  Memory peak: [GB]
  VRAM used: [GB]
  Throughput: [tok/s]
  Status: PASS ✅ or FAIL ❌
```

---

## Engine #2: Upstream SASS Implementation

### Source
**Repository:** https://github.com/alesha-pro/llm.asm.git  
**Commit:** `ac8685a0aa4b676d90ecd4ad006153501ab0cf0c` (PR #132 - SM120 Linux-static)  
**Author:** Alexey Supranovich (@alesha-pro)

### Build Steps

```bash
# 1. Create separate workspace
mkdir -p ~/workspaces
cd ~/workspaces

# 2. Clone upstream
git clone https://github.com/alesha-pro/llm.asm.git llm-asm-upstream-sm120
cd llm-asm-upstream-sm120

# 3. Checkout specific commit
git checkout --detach ac8685a0aa4b676d90ecd4ad006153501ab0cf0c

# 4. Install dependencies (if needed)
# See PORTING_SM120.md in that commit

# 5. Build SM120 target
cd 00-engine
make TARGET=nvidia-gb20x bin/asm-llm-gpu 2>&1 | tee build.log

# 6. Verify binary exists
ls -lh bin/asm-llm-gpu
file bin/asm-llm-gpu
```

### Expected Output
```
Build Output:
  nasm [options] ... ✅
  ptxas -arch=sm_120 ... ✅
  g++ [linking] ... ✅
  Binary: bin/asm-llm-gpu (ELF x86-64)
  Size: ~2-5 MB
  Build time: ~2-5 minutes
```

### Test Command
```bash
# Copy model to upstream directory
cp /workspaces/DragonNova-LLM/models/qwen3-0.6b-q8_0.asmbin \
   ~/workspaces/llm-asm-upstream-sm120/

# Run inference
cd ~/workspaces/llm-asm-upstream-sm120/00-engine
./bin/asm-llm-gpu -m qwen3-0.6b-q8_0.asmbin \
                   -p "What is the capital of France?" \
                   -n 50 > /tmp/sass_output.log 2>&1
echo "Exit code: $?"
head -20 /tmp/sass_output.log
```

### Expected Output
```
SASS Engine Output:
  Token count: ~50 (should be <30 seconds)
  Text: Should be similar to PTX
  Format: Same as PTX
  Memory usage: ~2.8-3.2 GB peak
  Status: ✅ WORKING or ⚠️ DIFFERENT
```

### Metrics to Record
```
SASS Results:
  Binary: asm-llm-gpu (upstream)
  Build commit: ac8685a0
  First token (ID): [number]
  Next 10 tokens: [numbers]
  Total tokens: [count]
  Execution time: [seconds]
  Memory peak: [GB]
  VRAM used: [GB]
  Throughput: [tok/s]
  Status: PASS ✅ or FAIL ❌ or DIFFERENT ⚠️
```

---

## Engine #3: llama.cpp (Optional)

### Source
**Repository:** https://github.com/ggerganov/llama.cpp  
**Purpose:** Establish baseline for correctness/speed  
**Status:** Optional (use if available)

### Installation
```bash
# Clone and build (if not installed)
git clone https://github.com/ggerganov/llama.cpp.git
cd llama.cpp
make -j$(nproc)

# Or use system package (if available)
sudo apt install llama-cpp
```

### Model Conversion
```bash
# llama.cpp uses .gguf format, not .asmbin
# Convert Qwen3-0.6B to .gguf if available
# (May require separate conversion step)

# For now, use existing .gguf if available
ls ~/.cache/huggingface/hub/*gguf 2>/dev/null
```

### Test Command
```bash
cd ~/llama.cpp
./main -m qwen3-0.6b.gguf \
       -p "What is the capital of France?" \
       -n 50 \
       --gpu-layers 32 > /tmp/llama_output.log 2>&1
head -20 /tmp/llama_output.log
```

### Metrics to Record
```
llama.cpp Results:
  Binary: llama.cpp/main
  Version: [commit hash]
  First token (ID): [number]
  Next 10 tokens: [numbers]
  Total tokens: [count]
  Execution time: [seconds]
  Memory peak: [GB]
  Throughput: [tok/s]
  Status: PASS ✅ or N/A (not installed)
```

---

## Comparison Matrix

### Test 1: Token-Level Correctness

```
Prompt: "What is the capital of France?"

PTX Output (ours):        [1234, 5678, 9012, ...] → "Paris"
SASS Output (upstream):   [1234, 5678, 9012, ...] → "Paris"
llama.cpp (baseline):     [1234, 5678, 9012, ...] → "Paris"

Comparison:
  PTX vs SASS:    ✅ MATCH (bit-exact) or ⚠️ DIFFER (< 1e-6) or ❌ MISMATCH
  PTX vs llama:   ✅ MATCH (bit-exact) or ⚠️ DIFFER (< 1e-6) or ❌ MISMATCH
```

### Test 2: Throughput (tok/s)

```
Model: Qwen3-0.6B-Q8_0
Hardware: RTX 5060 Ti (16 GB VRAM)

PTX Engine (ours):        6.7 tok/s (documented)
SASS Engine (upstream):   TBD tok/s (to be measured)
llama.cpp:                TBD tok/s (optional)

Analysis:
  Which is faster?
  Which is more stable (variance)?
  Why the difference?
```

### Test 3: Memory Usage

```
Peak VRAM during inference:

PTX Engine:               2.8 GB (measured)
SASS Engine:              TBD GB (to be measured)
llama.cpp:                TBD GB (optional)

Analysis:
  Which uses memory more efficiently?
  Any memory leaks?
```

### Test 4: Numerical Correctness

```
Full 28-layer forward pass on RTX 5060 Ti:

PTX vs CPU reference:     cosine distance = 1.0 (bit-exact) ✅
SASS vs CPU reference:    cosine distance = ? (to be measured)
Tolerance:                < 1e-6 (acceptable)

Analysis:
  Are both GPU implementations numerically correct?
  Any accumulated rounding errors?
```

---

## Test Harness (Python Script)

Create: `test/comparative/compare_engines.py`

```python
#!/usr/bin/env python3
"""
Comparative test harness for PTX, SASS, and llama.cpp engines.
Records: token IDs, throughput, memory, numerical correctness.
"""

import subprocess
import json
import time
import os
from pathlib import Path

def run_engine(engine_name, engine_path, model_path, prompt, num_tokens=50):
    """Run an engine and collect metrics."""
    
    start_time = time.time()
    result = subprocess.run(
        [engine_path, "-m", model_path, "-p", prompt, "-n", str(num_tokens)],
        capture_output=True,
        text=True,
        timeout=120
    )
    elapsed = time.time() - start_time
    
    # Parse output to extract token IDs (engine-specific)
    tokens = parse_tokens(result.stdout, engine_name)
    
    # Calculate throughput
    throughput = len(tokens) / elapsed if elapsed > 0 else 0
    
    return {
        "engine": engine_name,
        "status": "PASS" if result.returncode == 0 else "FAIL",
        "tokens": tokens,
        "token_count": len(tokens),
        "execution_time": elapsed,
        "throughput_tok_s": throughput,
        "stdout": result.stdout[:500],  # First 500 chars
        "stderr": result.stderr[:500] if result.stderr else "",
    }

def compare_tokens(ptx_result, sass_result, llama_result=None):
    """Compare token sequences across engines."""
    
    comparisons = {}
    
    # PTX vs SASS
    if ptx_result and sass_result:
        match = ptx_result["tokens"] == sass_result["tokens"]
        comparisons["ptx_vs_sass"] = {
            "match": match,
            "ptx_first_10": ptx_result["tokens"][:10],
            "sass_first_10": sass_result["tokens"][:10],
        }
    
    # PTX vs llama.cpp
    if ptx_result and llama_result:
        match = ptx_result["tokens"] == llama_result["tokens"]
        comparisons["ptx_vs_llama"] = {
            "match": match,
            "ptx_first_10": ptx_result["tokens"][:10],
            "llama_first_10": llama_result["tokens"][:10],
        }
    
    return comparisons

def main():
    # Configuration
    model_path = Path("/workspaces/DragonNova-LLM/models/qwen3-0.6b-q8_0.asmbin")
    prompt = "What is the capital of France?"
    num_tokens = 50
    
    results = {}
    
    # Test 1: Our PTX engine
    print("[1/3] Testing PTX engine...")
    ptx_result = run_engine(
        "ptx",
        "/workspaces/DragonNova-LLM/00-engine/spike-sm120/bin/asm-llm-gpu",
        str(model_path),
        prompt,
        num_tokens
    )
    results["ptx"] = ptx_result
    print(f"  Status: {ptx_result['status']}, {ptx_result['token_count']} tokens, {ptx_result['throughput_tok_s']:.2f} tok/s")
    
    # Test 2: Upstream SASS engine (if available)
    sass_path = Path(os.path.expanduser("~/workspaces/llm-asm-upstream-sm120/00-engine/bin/asm-llm-gpu"))
    if sass_path.exists():
        print("[2/3] Testing SASS engine...")
        sass_result = run_engine(
            "sass",
            str(sass_path),
            str(model_path),
            prompt,
            num_tokens
        )
        results["sass"] = sass_result
        print(f"  Status: {sass_result['status']}, {sass_result['token_count']} tokens, {sass_result['throughput_tok_s']:.2f} tok/s")
    else:
        print("[2/3] SASS engine not found (skipped)")
        results["sass"] = None
    
    # Test 3: llama.cpp (optional)
    if os.path.exists("./llama.cpp/main"):
        print("[3/3] Testing llama.cpp...")
        llama_result = run_engine(
            "llama",
            "./llama.cpp/main",
            str(model_path),
            prompt,
            num_tokens
        )
        results["llama"] = llama_result
        print(f"  Status: {llama_result['status']}, {llama_result['token_count']} tokens, {llama_result['throughput_tok_s']:.2f} tok/s")
    else:
        print("[3/3] llama.cpp not found (skipped)")
        results["llama"] = None
    
    # Compare results
    print("\n=== COMPARISON ===")
    comparisons = compare_tokens(
        results["ptx"],
        results["sass"],
        results["llama"]
    )
    
    # Save results
    output_file = Path("test/results/comparative_results.json")
    output_file.write_text(json.dumps({
        "timestamp": time.time(),
        "hardware": "RTX 5060 Ti",
        "model": "Qwen3-0.6B-Q8_0",
        "prompt": prompt,
        "results": results,
        "comparisons": comparisons,
    }, indent=2))
    
    print(f"Results saved to {output_file}")
    return results

if __name__ == "__main__":
    main()
```

---

## Execution Timeline

| Step | Task | Effort | Blocker | Status |
|------|------|--------|---------|--------|
| 1 | Record PTX baseline | 10 min | None | ⏳ Ready |
| 2 | Clone upstream at ac8685a0 | 5 min | Network | ⏳ Ready |
| 3 | Build SASS engine | 10-15 min | Compiler | ⏳ Ready |
| 4 | Test SASS basic execution | 10 min | None | ⏳ Ready |
| 5 | Record SASS metrics | 10 min | None | ⏳ Ready |
| 6 | Run comparison harness | 5 min | None | ⏳ Ready |
| 7 | Analyze results | 20 min | None | ⏳ Ready |
| 8 | Document findings | 15 min | None | ⏳ Ready |
| **TOTAL** | | **75 min** | | ⏳ |

---

## Success Criteria

### Must Have
- [x] PTX engine baseline recorded
- [ ] SASS engine built successfully
- [ ] SASS engine runs without crash
- [ ] Token sequences compared (match, differ, or mismatch)
- [ ] Throughput comparison documented

### Should Have
- [ ] Numerical correctness measured (cosine distance)
- [ ] Memory usage compared
- [ ] Detailed analysis of any differences
- [ ] Recommendations for Phase II

### Nice to Have
- [ ] llama.cpp baseline (if available)
- [ ] Performance profiling data
- [ ] Hardware utilization metrics

---

## Findings Template

After running all tests, populate this section:

### Summary
- **PTX Status:** [PASS/FAIL]
- **SASS Status:** [PASS/FAIL/DIFFERENT]
- **Numerical Match:** [YES/NO/PARTIAL]
- **Speed Comparison:** PTX = [X] tok/s, SASS = [Y] tok/s

### Detailed Results
See `test/results/comparative_results.json`

### Conclusions
1. Are both implementations numerically correct?
2. Which is faster? Why?
3. Are there any bugs or inconsistencies?
4. What should Phase II focus on?

---

**Last Updated:** 2026-12-06 12:00 UTC  
**Status:** Plan ready for execution
