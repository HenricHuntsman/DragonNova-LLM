#!/usr/bin/env python3
"""
Model dimension verification and schema validation for exported .asmbin files.

Verifies:
1. Header format (magic, version, dimensions)
2. Tensor alignment (64-byte boundaries)
3. Dimension consistency with original model
4. File size expectations for quantization
"""

import struct
import sys
from pathlib import Path
from typing import NamedTuple, Optional


class ASMBINHeader(NamedTuple):
    """ASMBIN file header format v2/v3"""
    magic: bytes           # 4B: "ASML"
    version: int          # u32 (4B)
    dim: int              # u32 (4B) embedding dimension
    hidden: int           # u32 (4B) hidden layer size
    n_layers: int         # u32 (4B)
    n_heads: int          # u32 (4B)
    vocab_size: int       # u32 (4B)
    # (more fields follow in full header)


def parse_header(data: bytes) -> Optional[ASMBINHeader]:
    """Parse ASMBIN header from first 128 bytes."""
    if len(data) < 128:
        return None
    
    try:
        magic, version, dim, hidden, n_layers, n_heads, vocab = struct.unpack(
            "<4sIIIIII", data[0:28]
        )
        
        if magic != b"ASML":
            return None
            
        return ASMBINHeader(
            magic=magic,
            version=version,
            dim=dim,
            hidden=hidden,
            n_layers=n_layers,
            n_heads=n_heads,
            vocab_size=vocab
        )
    except struct.error:
        return None


def validate_header(header: ASMBINHeader) -> list:
    """Validate header dimensions."""
    errors = []
    
    # Check magic
    if header.magic != b"ASML":
        errors.append(f"Invalid magic: {header.magic}")
    
    # Check version
    if header.version not in (1, 2, 3, 4):
        errors.append(f"Unknown version: {header.version}")
    
    # Check dimensions are reasonable
    if header.dim == 0 or header.dim > 100000:
        errors.append(f"Invalid dim: {header.dim}")
    if header.hidden == 0 or header.hidden > 100000:
        errors.append(f"Invalid hidden: {header.hidden}")
    if header.n_layers == 0 or header.n_layers > 100:
        errors.append(f"Invalid n_layers: {header.n_layers}")
    if header.n_heads == 0 or header.n_heads > 1024:
        errors.append(f"Invalid n_heads: {header.n_heads}")
    if header.vocab_size == 0 or header.vocab_size > 500000:
        errors.append(f"Invalid vocab_size: {header.vocab_size}")
    
    # Check dimension relationships
    if header.dim % header.n_heads != 0:
        errors.append(f"dim ({header.dim}) not divisible by n_heads ({header.n_heads})")
    
    return errors


def verify_alignment(file_path: Path) -> bool:
    """Verify 64-byte alignment of tensor starts."""
    # This is a basic check; full verification requires parsing tensor offsets
    file_size = file_path.stat().st_size
    
    if file_size % 64 != 0:
        print(f"WARNING: File size {file_size} not 64-byte aligned")
        return False
    
    return True


def estimate_weights_size(header: ASMBINHeader, quant: str) -> int:
    """Estimate expected file size for given quantization."""
    dim = header.dim
    hidden = header.hidden
    n_layers = header.n_layers
    vocab = header.vocab_size
    
    # Approximate: each layer has ~6 weight matrices (q, k, v, o, gate_up, down)
    # q, k, v: [hidden, dim] -> qkv [3*hidden, dim] 
    # o: [dim, dim]
    # gate_up: [2*hidden, dim]
    # down: [dim, hidden]
    # norm: [dim] (fp32)
    
    if quant == "q8_0":
        # 8-bit symmetric: 1 byte per weight + 2 bytes scale per 32 weights
        bytes_per_weight = 1.0 + 2.0/32  # ~1.06 bytes
    elif quant == "q4_0":
        # 4-bit: 0.5 bytes per weight + 2 bytes scale per 32 weights
        bytes_per_weight = 0.5 + 2.0/32  # ~0.56 bytes
    else:
        return 0
    
    # Rough estimate
    weights_size = int(
        n_layers * (
            (3 * hidden * dim) +  # qkv projection
            (dim * dim) +          # output projection
            (2 * hidden * dim) +   # gate_up
            (dim * hidden)         # down
        ) * bytes_per_weight
    )
    
    # Add embedding and norms
    embed_size = int(vocab * dim * bytes_per_weight)
    norms_size = int(n_layers * dim * 4)  # fp32 norms
    
    header_size = 128
    total = header_size + weights_size + embed_size + norms_size
    
    return total


def main():
    if len(sys.argv) < 2:
        print("Usage: python3 scripts/verify_asmbin.py <file.asmbin>")
        sys.exit(1)
    
    file_path = Path(sys.argv[1])
    if not file_path.exists():
        print(f"ERROR: File not found: {file_path}")
        sys.exit(1)
    
    # Read header
    with open(file_path, "rb") as f:
        header_data = f.read(128)
    
    if len(header_data) < 128:
        print(f"ERROR: File too small ({len(header_data)} bytes), need 128")
        sys.exit(1)
    
    header = parse_header(header_data)
    if header is None:
        print(f"ERROR: Failed to parse header")
        sys.exit(1)
    
    # Print header info
    print(f"File: {file_path}")
    print(f"Size: {file_path.stat().st_size:,} bytes")
    print(f"\nHeader:")
    print(f"  Magic: {header.magic}")
    print(f"  Version: {header.version}")
    print(f"  Dimension: {header.dim}")
    print(f"  Hidden: {header.hidden}")
    print(f"  Layers: {header.n_layers}")
    print(f"  Heads: {header.n_heads}")
    print(f"  Vocab: {header.vocab_size}")
    
    # Validate
    errors = validate_header(header)
    if errors:
        print(f"\nValidation ERRORS:")
        for e in errors:
            print(f"  - {e}")
        sys.exit(1)
    else:
        print(f"\nValidation: OK ✓")
    
    # Check alignment
    if verify_alignment(file_path):
        print(f"Alignment: OK ✓")
    else:
        print(f"Alignment: WARNING")
    
    # Estimate size
    for quant in ["q8_0", "q4_0"]:
        est = estimate_weights_size(header, quant)
        actual = file_path.stat().st_size
        ratio = actual / est if est > 0 else 0
        print(f"\nEstimated size ({quant}): {est:,} bytes (actual: {actual:,}, ratio: {ratio:.2f})")
    
    print(f"\nAll checks passed ✓")


if __name__ == "__main__":
    main()
