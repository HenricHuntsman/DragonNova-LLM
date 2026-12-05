# DragonNova-LLM build configuration (CPU-first).
# Override on the command line: make -f Makefile dragonnova THREADS=4 ...

# Default model (HF safetensors dir for export, or a .asmbin to run directly)
MODEL_DIR   ?= models/qwen3-0.6b-bf16
MODEL       ?= models/qwen3-0.6b-q8_0.asmbin

# CPU tuning
THREADS     ?= 4
CTX         ?= 4096
PROMPT      ?= The capital of France is
NTOK        ?= 64

# QEMU
RAM         ?= 2G
SMP         ?= 4