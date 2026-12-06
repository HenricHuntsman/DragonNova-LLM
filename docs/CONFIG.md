# DragonNova Config System Reference

This document describes the configuration system for the DragonNova-LLM command-line interface.

## Overview

DragonNova uses a layered configuration system with the following precedence (highest to lowest):

1. **CLI arguments** (command-line flags like `--threads`, `--ctx`)
2. **Environment variables** (e.g., `DRAGONNOVA_THREADS`, `DRAGONNOVA_CTX`)
3. **Config file** (`~/.config/dragonnova/config`)
4. **Built-in defaults** (hardcoded fallbacks in cli.py)
5. **Build config** (`dragonnova/config.mk` for build-time defaults)

This means CLI arguments override everything, environment variables override config files and defaults, etc.

## Configuration Variables

### Core Inference Parameters

| Variable | Env Var | CLI Flag | Default | Description |
|----------|---------|----------|---------|-------------|
| `threads` | `DRAGONNOVA_THREADS` | `-t, --threads` | `4` | Number of CPU threads for parallel decoding |
| `ctx` | `DRAGONNOVA_CTX` | `-c, --ctx` | `2048` | Context window size (tokens) |
| `temp` | `DRAGONNOVA_TEMP` | `--temp, --temperature` | `0.0` | Temperature for sampling (0.0 = greedy) |
| `topp` | `DRAGONNOVA_TOPP` | `--topp` | `0.95` | Top-p probability for nucleus sampling |
| `seed` | `DRAGONNOVA_SEED` | `--seed` | `42` | Random seed for reproducibility |

### Model and Engine

| Variable | Env Var | CLI Flag | Default | Description |
|----------|---------|----------|---------|-------------|
| `MODEL` | `DRAGONNOVA_MODEL` | `-m, --model` | `models/qwen3-0.6b-q8_0.asmbin` | Path to .asmbin model file |
| `MODEL_DIR` | (no env var) | (no CLI) | `models/qwen3-0.6b-bf16` | HuggingFace model directory for export |
| Engine Binary | `DRAGONNOVA_ENGINE` | (no CLI) | Auto-detected | Path to `asm-llm` binary |
| Data Directory | `DRAGONNOVA_DATA` | (no CLI) | Auto-detected | Base directory for data/models |

### Generation Parameters

| Variable | Env Var | CLI Flag | Default | Description |
|----------|---------|----------|---------|-------------|
| `PROMPT` | (no env var) | `-p, --prompt` | `"The capital of France is"` | Initial prompt text |
| `NTOK` | (no CLI) | `-n` | `64` | Maximum tokens to generate |

### QEMU/Emulation

| Variable | Default | Description |
|----------|---------|-------------|
| `RAM` | `2G` | Memory allocated for QEMU |
| `SMP` | `4` | CPUs allocated to QEMU |

## Configuration File

The config file is located at **`~/.config/dragonnova/config`** and uses a simple `KEY=VALUE` format with `#` comments:

```bash
# DragonNova configuration
# Lines with = are parsed as KEY=VALUE pairs
# Comments (lines starting with #) are ignored
# Invalid lines are silently ignored

threads = 8
ctx = 8192
temp = 0.7
topp = 0.90
seed = 123
```

### Parsing Rules

- **Format**: `KEY = VALUE` (whitespace around `=` is stripped)
- **Comments**: Lines starting with `#` are ignored
- **Blank lines**: Ignored
- **Invalid syntax**: Silently ignored (malformed lines don't crash)
- **Case sensitivity**: Keys are case-sensitive (use lowercase)
- **Value types**: All values are strings; type conversion happens in the CLI

### File Location Detection

DragonNova looks for `~/.config/dragonnova/config` on startup. If the file doesn't exist, all defaults are used. The file is optional.

## Environment Variables

Environment variables override config file values. Each is prefixed with `DRAGONNOVA_`:

```bash
# Set context to 8192 tokens
export DRAGONNOVA_CTX=8192

# Set 12 threads
export DRAGONNOVA_THREADS=12

# Set custom model
export DRAGONNOVA_MODEL=/path/to/model.asmbin

# Run inference
dragonnova run -p "Hello, world!"
```

The precedence check in `load_config()` ensures that if `DRAGONNOVA_<VAR>` is set, the value from the config file is not used (the environment variable takes precedence).

## CLI Arguments

CLI arguments override everything. Example:

```bash
# Config file has threads=4, but CLI overrides to 8
dragonnova run -t 8 -c 2048 -p "prompt text" -n 100
```

### Available CLI Arguments

**Global options** (work with all commands):
- `-m, --model PATH` — Custom model binary
- `-t, --threads N` — CPU threads
- `-c, --ctx N` — Context length
- `--temp FLOAT` — Temperature
- `--topp FLOAT` — Top-p
- `--seed INT` — Random seed
- `--raw` — Disable Qwen3 chat template
- `--think` — Enable Qwen3 reasoning mode
- `--no-batch` — Disable batched prefill

**Run command**:
```bash
dragonnova run [OPTIONS] -p "prompt" -n MAX_TOKENS
```

**Chat command**:
```bash
dragonnova chat [OPTIONS]  # Interactive multi-turn chat
```

**Bench command**:
```bash
dragonnova bench [OPTIONS]  # Benchmark decode speed across thread counts
```

**Doctor command**:
```bash
dragonnova doctor  # Diagnose engine/model/toolchain
```

**Models command**:
```bash
dragonnova models  # List available models
```

**Version command**:
```bash
dragonnova version  # Print version
```

## Build Configuration (config.mk)

The build-time configuration in `dragonnova/config.mk` sets defaults used when building:

```makefile
MODEL_DIR   ?= models/qwen3-0.6b-bf16
MODEL       ?= models/qwen3-0.6b-q8_0.asmbin
THREADS     ?= 4
CTX         ?= 4096
PROMPT      ?= The capital of France is
NTOK        ?= 64
RAM         ?= 2G
SMP         ?= 4
```

These can be overridden on the Make command line:

```bash
make dragonnova THREADS=8 CTX=8192
```

## Configuration Examples

### Example 1: Minimal Setup

Create `~/.config/dragonnova/config`:
```bash
threads = 4
ctx = 2048
```

Then run:
```bash
dragonnova run -p "What is AI?"
```

Configuration: threads=4 (from file), ctx=2048 (from file), seed=42 (default), temp=0.0 (default).

### Example 2: Environment Variable Override

```bash
export DRAGONNOVA_THREADS=12
export DRAGONNOVA_CTX=4096

dragonnova run -p "Explain quantum computing"
```

The file still provides other values, but `DRAGONNOVA_THREADS` and `DRAGONNOVA_CTX` override them.

### Example 3: CLI Override Everything

```bash
dragonnova run \
  -t 8 \
  -c 2048 \
  -p "Tell me a story" \
  -n 128 \
  --temp 0.8 \
  --seed 42
```

All values come from CLI flags, file and env vars are ignored (unless not provided on CLI).

### Example 4: Benchmark with Custom Threads

Config file `~/.config/dragonnova/config`:
```bash
temp = 0.5
```

Run:
```bash
# Tests threads 1,2,4,6,8,12 for speed; uses temp=0.5 from file
dragonnova bench
```

### Example 5: Chat Mode with Preconfigured Setup

Config file:
```bash
threads = 6
ctx = 4096
temp = 0.7
topp = 0.95
```

Run:
```bash
# Multi-turn chat with 6 threads, 4096 context
dragonnova chat
```

Type messages and get responses. Configuration is applied to the engine on startup.

## Troubleshooting

### "engine not found" or "model not found"

The CLI searches for the engine and model in several locations. Set environment variables to override:

```bash
export DRAGONNOVA_ENGINE=/path/to/asm-llm
export DRAGONNOVA_MODEL=/path/to/model.asmbin
dragonnova run -p "test"
```

Or use CLI flags:
```bash
dragonnova run -m /path/to/model.asmbin -p "test"
```

### Config file not being read

Ensure the config file exists and is readable:
```bash
cat ~/.config/dragonnova/config  # Should show your settings
```

If the file doesn't exist, all defaults are used. The absence of a config file is not an error.

### Environment variable not working

Verify it's set:
```bash
echo $DRAGONNOVA_THREADS  # Should print the value

# If empty, set it:
export DRAGONNOVA_THREADS=8
dragonnova run -p "test"
```

Environment variable names are case-sensitive and must start with `DRAGONNOVA_`.

### How to check current configuration

Use the `doctor` command:
```bash
dragonnova doctor
```

This shows:
- Engine path
- Model path
- Current config (threads, ctx, temp)
- CPU features (AVX2, AVX-512, VNNI)
- Available tools (nasm, ld, objcopy)

## Implementation Details

### load_config() Function

The Python CLI function `load_config()` in `dragonnova/cli.py`:

1. Starts with **environment variable defaults** for each key
2. If the config file exists (`~/.config/dragonnova/config`), **reads it line-by-line**
3. For each `KEY=VALUE` line:
   - Strips comments and whitespace
   - Checks if `DRAGONNOVA_<KEY>` env var is set
   - If NOT set, uses the file value
   - If set, keeps the env var value (precedence)
4. Returns a dict with all config values

### run_engine() Function

When executing the engine, the CLI:

1. Calls `load_config()` to get current settings
2. For each setting, checks CLI args first
3. If not provided on CLI, uses config value
4. Passes final values to the engine binary via command-line flags

## See Also

- **Build System**: `dragonnova/config.mk`
- **CLI Source**: `dragonnova/cli.py`
- **Test Suite**: `tests/test_config.sh`
- **Installation**: `make install` (see root Makefile)
