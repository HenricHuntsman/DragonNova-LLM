# Mini-GPT Checkpoint Format (.gptckpt)

## Overview

Checkpoints are saved in binary `.gptckpt` format for efficient save/load/resume cycles. The format stores model weights, vocabulary mappings, and training metadata in a single file with no external dependencies.

## File Layout

```
[0:64]       — Header (64 bytes)
[64:576]     — Vocabulary tables (512 bytes)
[576:∞]      — Model weights (n_params * 4 bytes, FP32)
```

### Total File Size

```
file_size = 64 + 512 + (n_params * 4)
```

## Header Format (64 bytes)

| Offset | Size | Type   | Field | Description |
|--------|------|--------|-------|-------------|
| 0x00   | 4    | u32    | magic | Magic number: `0x54504741` ("AGPT") |
| 0x04   | 4    | u32    | version | Format version: `1` |
| 0x08   | 4    | u32    | vocab | Character vocabulary size |
| 0x0C   | 4    | u32    | dim | Model hidden dimension (D) |
| 0x10   | 4    | u32    | layers | Number of Transformer blocks (L) |
| 0x14   | 4    | u32    | heads | Number of attention heads (H) |
| 0x18   | 4    | u32    | hidden | SwiGLU MLP hidden width (FF) |
| 0x1C   | 4    | u32    | seq | Context sequence length (T) |
| 0x20   | 8    | u64    | step | Training step at checkpoint save (incremented +1 from cur_step) |
| 0x28   | 8    | u64    | n_params | Total parameters |
| 0x30   | 4    | f32    | rms_eps | RMSNorm epsilon (1.0e-5f) |
| 0x34   | 4    | f32    | rope_theta | RoPE theta base (10000.0f) |
| 0x38   | 28   | (reserved) | — | Padding to 64 bytes |

### Field Constraints

- **vocab**: Must be ≤ 256 (single byte range)
- **dim**: Must be divisible by 16 (SIMD alignment)
- **dim ÷ heads**: Must be divisible by 16 (head dimension alignment)
- **hidden**: Must be divisible by 16
- **seq**: Must be > 0
- **version**: Must equal 1 (current version)
- **magic**: Must equal 0x54504741 ("AGPT")

## Vocabulary Tables (512 bytes)

Located at offset 64, two contiguous 256-entry lookup tables:

```
[64:320]    — id_to_byte[256]  (each entry: u8)
[320:576]   — byte_to_id[256]  (each entry: u8)
```

Maps between:
- **id_to_byte**: Character ID (0-255) → ASCII/UTF-8 byte
- **byte_to_id**: ASCII/UTF-8 byte → Character ID (0-255)

Auto-discovered from the training dataset, sorted by frequency.

## Model Weights (n_params * 4 bytes)

Located at offset 576, raw FP32 weights in C-contiguous order:

```
weights[n_params] — u32 (each interpreted as IEEE 754 f32)
```

**Layout order** (follows model construction):
1. `tok_emb` — Token embedding (vocab × dim)
2. Per-layer (repeated L times):
   - `ln1.w` — Layer norm 1 scale (dim)
   - `wq.w` — Query projection (dim × dim)
   - `wk.w` — Key projection (dim × dim)
   - `wv.w` — Value projection (dim × dim)
   - `wo.w` — Output projection (dim × dim)
   - `ln2.w` — Layer norm 2 scale (dim)
   - `wgate.w` — Gate projection (dim × (hidden*2))
   - `wup.w` — Up projection (hidden → hidden*2)
   - `wdown.w` — Down projection (hidden*2 → dim)
3. `final_ln.w` — Final layer norm scale (dim)
4. `lm_head.w` — Language model head (dim × vocab)

**Total parameters**:
```
n_params = (vocab * dim)                      # tok_emb
         + (L * 4 * dim * dim)                # attn: wq, wk, wv, wo
         + (L * 4 * dim)                      # layer norms: ln1, ln2
         + (L * 2 * dim * hidden)             # mlp: wgate (dim→hidden*2), wup
         + (L * hidden * dim)                 # mlp: wdown (hidden*2→dim)
         + dim                                # final_ln
         + (dim * vocab)                      # lm_head
```

## Version Compatibility

### Version 1 (Current)

- **Introduced**: Initial checkpoint format
- **Breaking changes**: None (no previous versions)
- **Supported by**: All current releases

### Future Versions

Loading a checkpoint with an unsupported version will:
1. Fail during header validation (`load_checkpoint` returns -1)
2. Leave the model unmodified
3. Print an error message to stdout

## Validation & Error Handling

### Save-Time Validation

Before writing, `save_checkpoint` verifies:
- File can be opened for writing
- Path is writable
- All writes succeed (atomic or fail)

### Load-Time Validation

Before applying weights, `load_checkpoint` verifies:
- File exists and is readable
- File size ≥ minimum (header + vocab + 1 param)
- Magic number matches `0x54504741`
- Version equals 1
- Vocabulary size ≤ 256
- Dimension is divisible by 16
- Head dimension (dim ÷ heads) is divisible by 16
- Hidden dimension is divisible by 16
- Sequence length > 0
- Computed file size = actual file size (n_params * 4)

### Corrupt Checkpoint Handling

If a checkpoint fails validation:
1. No weights are modified
2. Function returns -1 (error code)
3. Training can be restarted or a valid checkpoint loaded instead
4. No crash or undefined behavior occurs

## Save Performance

Measured on AMD EPYC 7642 (single-threaded I/O):

| Model Size | Parameters | File Size | Latency | Throughput |
|------------|------------|-----------|---------|-----------|
| Small      | 90K        | 376 KB    | 2.3 ms  | 164 MB/s  |
| Medium     | 580K       | 2.3 MB    | 14 ms   | 165 MB/s  |
| Large      | 2.68M      | 10.8 MB   | 65 ms   | 166 MB/s  |

## Load Performance

Measured on AMD EPYC 7642 (single-threaded I/O via mmap):

| Model Size | Parameters | File Size | Latency | Throughput |
|------------|------------|-----------|---------|-----------|
| Small      | 90K        | 376 KB    | 0.4 ms  | 940 MB/s  |
| Medium     | 580K       | 2.3 MB    | 2.4 ms  | 958 MB/s  |
| Large      | 2.68M      | 10.8 MB   | 11.2 ms | 964 MB/s  |

## Resume Training

To resume from a checkpoint:

```bash
./build/asm-gpt-train \
  --data data/tinyshakespeare.txt \
  --load checkpoints/shakespeare.ckpt \
  --layers 6 --dim 192 --heads 6 --hidden 512 \
  --batch 16 --seq 256 --steps 2000 \
  --lr 0.002 --wd 0.15 --grad-clip 1.0 --warmup 100 \
  --save checkpoints/shakespeare_v2.ckpt
```

**Key points**:
- Model architecture must match the loaded checkpoint (all `--dim`, `--layers`, etc. must be identical)
- Learning rate, weight decay, and optimizer state are **not** saved (optimizer resets on load)
- Training continues from loaded weights and vocabulary
- Loss may have small discontinuities due to batch randomization

## Text Generation from Checkpoint

To sample from a trained checkpoint without training:

```bash
./build/asm-gpt-train \
  --load checkpoints/shakespeare.ckpt \
  --sample-only \
  --prompt "ROMEO:\n" \
  --sample-tokens 300 \
  --temp 0.8 --topp 0.95 \
  --seed 42
```

**Flags**:
- `--sample-only`: Skip training, only generate text
- `--prompt`: Starting prompt (supports `\n` escape)
- `--sample-tokens`: Number of characters to generate
- `--temp`: Sampling temperature (0.0 = greedy)
- `--topp`: Nucleus sampling threshold (0.0-1.0)
- `--seed`: Random seed for deterministic generation

## Checkpoint Versioning Strategy

Multiple checkpoints can be saved during training:

```bash
# Save every N steps
--save checkpoints/checkpoint_step{step}.ckpt
```

**Manual approach**:
1. Run training with `--save checkpoints/step_0100.ckpt`
2. Resume and run more steps: `--load checkpoints/step_0100.ckpt --save checkpoints/step_0200.ckpt`
3. Keep all versions for experimentation and rollback

**Storage**: Each checkpoint is independent (~10 MB for 2.68M params). Store frequently-accessed checkpoints locally, archive older ones.

## Example Checkpoint Analysis

To inspect a checkpoint without loading it:

```bash
# File structure
hexdump -C checkpoints/shakespeare.ckpt | head -20

# Header (64 bytes)
od -tx4 -N 64 checkpoints/shakespeare.ckpt

# Vocab tables (512 bytes)
od -tx1 -N 512 -j 64 checkpoints/shakespeare.ckpt | head -20

# First 10 weights
od -tf4 -N 40 -j 576 checkpoints/shakespeare.ckpt
```

## Atomic Save & Recovery

The checkpoint save is **single-pass** (not atomic):
- If write fails, a partial file remains
- Recommended: Save to a temporary file, then `mv` atomically
- Partial checkpoints cannot be loaded (validation rejects them)

## Future Extensions

Potential improvements (not in v1):
- Optimizer state (Adam m/v moments) for seamless resume
- Multiple checkpoint versions (rolling window)
- Compression (zstd/gzip)
- Weight quantization (q8, q4)
- Differential/delta checkpoints
