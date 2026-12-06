# --- Cross-platform toolchain detection ---
# Linux  : GNU binutils (ld, objcopy) supports all ELF and linker-script flags natively.
# macOS  : Apple ld/objcopy only targets Mach-O; use LLVM (ld.lld, llvm-objcopy) or mold.
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
  LLVM_BIN := $(firstword \
    $(wildcard /opt/homebrew/opt/llvm/bin) \
    $(wildcard /usr/local/opt/llvm/bin) \
    $(wildcard /opt/local/libexec/llvm-devel/bin) \
    $(wildcard /opt/local/libexec/llvm-21/bin) \
    $(wildcard /opt/local/libexec/llvm-19/bin) \
    $(wildcard /opt/local/libexec/llvm-18/bin) \
    $(wildcard /opt/local/libexec/llvm-17/bin) \
    $(patsubst %/,%,$(dir $(shell command -v ld.lld 2>/dev/null))) \
  )
  OS_LD   := $(if $(LLVM_BIN),$(LLVM_BIN)/ld.lld,ld.lld)
  OBJCOPY := $(if $(LLVM_BIN),$(LLVM_BIN)/llvm-objcopy,llvm-objcopy)
  LD      := $(if $(shell command -v mold 2>/dev/null),mold,$(OS_LD))
else
  LD      := ld
  OBJCOPY := objcopy
  OS_LD   := ld
endif

NASM := nasm

LDFLAGS := --gc-sections -s -z noexecstack -z noseparate-code
BUILD   := build

# MODEL_ARCH selects the bare-metal kernel: qwen3 (default, .asmbin v1/v2, Qwen3-0.6B) or
# qwen35 (-DQWEN35=1, .asmbin v3, Qwen3.5-2B: DeltaNet + gated attention). `make os-qwen35` builds the latter.
MODEL_ARCH ?= qwen3
ifeq ($(MODEL_ARCH),qwen35)
OS_SUFFIX := -qwen35
MODEL     ?= models/qwen35-2b-q8_0-v3.asmbin
# the ~2 GB module needs a 4G guest
RAM       ?= 4G
endif

# Portable defaults (override on CLI, e.g. make inference FAST_Q8=0)
FAST_Q8 ?= 1
AVX1    ?= 0
# SSE2=1: x86-64 BASELINE build of the bare-metal OS only (`make os`): no AVX/AVX2/FMA/F16C/
# SSSE3 at all, so it runs on any x86-64 CPU (Core 2, Athlon 64/Phenom, ...). Implies
# FAST_Q8=1 and uses shared/matmul_sse2.asm. The Linux phases are not ported:
#   make BUILD=build-sse2 SSE2=1 os
SSE2    ?= 0
ifeq ($(SSE2),1)
FAST_Q8 := 1
MATMUL_SRC := matmul_sse2
ifeq ($(AVX1),1)
$(error SSE2=1 and AVX1=1 are different baselines; pick one)
endif
else
MATMUL_SRC := matmul
endif
# the qwen35 kernel's DeltaNet and attention paths are AVX2/FMA only
ifeq ($(MODEL_ARCH),qwen35)
ifneq ($(filter 1,$(SSE2) $(AVX1)),)
$(error MODEL_ARCH=qwen35 needs AVX2: build it without SSE2=1 or AVX1=1)
endif
endif
MODEL   ?= models/qwen3-0.6b-q8_0.asmbin
DATA    ?= data/tinyshakespeare.txt
SMP     ?= 16
RAM     ?= 2G
CMDLINE ?=
CHAT_SESSIONS ?= 1

ifneq ($(words $(CHAT_SESSIONS)),1)
$(error CHAT_SESSIONS must be one integer from 1 to 4)
endif
ifeq ($(filter 1 2 3 4,$(CHAT_SESSIONS)),)
$(error CHAT_SESSIONS must be an integer from 1 to 4)
endif

# Stamp file tracks FAST_Q8 / AVX1 / SSE2 compile-time toggles so toggling rebuilds cleanly
FAST_Q8_STAMP := $(BUILD)/.cfg_q8_$(FAST_Q8)_avx1_$(AVX1)_sse2_$(SSE2)
CHAT_SESSIONS_STAMP := $(BUILD)/.chat_sessions_$(CHAT_SESSIONS)

# --- Shared x86-64 NASM modules ---
SHARED_DIR := shared
AFLAGS     := -f elf64 -DFAST_Q8=$(FAST_Q8) -DAVX1=$(AVX1) -I$(SHARED_DIR)/

# --- Phase 1: Qwen3-0.6B Linux Inference Engine (12 KB static ELF) ---
P1_DIR  := 01-qwen3-inference
TARGET  := $(BUILD)/asm-llm
TEST    := $(BUILD)/test_math
TEST_Q4 := $(BUILD)/test_q4

P1_SHARED_OBJS := \
	$(BUILD)/syscalls.o \
	$(BUILD)/math.o \
	$(BUILD)/matmul.o \
	$(BUILD)/threads.o \
	$(BUILD)/tokenizer.o \
	$(BUILD)/pretok.o \
	$(BUILD)/transformer.o

P1_OBJS := $(P1_SHARED_OBJS) $(BUILD)/main.o

TEST_OBJS := \
	$(BUILD)/syscalls.o \
	$(BUILD)/math.o \
	$(BUILD)/matmul.o \
	$(BUILD)/test_math.o

TEST_Q4_OBJS := \
	$(BUILD)/syscalls.o \
	$(BUILD)/math.o \
	$(BUILD)/matmul.o \
	$(BUILD)/test_q4.o

# --- Phase 2: Bare-Metal Bootable LLM OS (22 KB Multiboot 1 kernel) ---
P2_DIR     := 02-baremetal-os
OS_BUILD   := $(BUILD)/os$(OS_SUFFIX)
OS_ELF64   := $(OS_BUILD)/asm-llm-os.elf64
OS_ELF     := $(BUILD)/asm-llm-os$(OS_SUFFIX).elf
OS_ISO     := $(BUILD)/asm-llm-os$(OS_SUFFIX).iso
OS_AFLAGS  := -f elf64 -DBARE_METAL -DFAST_Q8=$(FAST_Q8) -DAVX1=$(AVX1) -DSSE2=$(SSE2) -DMAX_CHAT_SESSIONS=$(CHAT_SESSIONS) -I$(SHARED_DIR)/ -I$(P2_DIR)/
ifeq ($(MODEL_ARCH),qwen35)
OS_AFLAGS  += -DQWEN35=1
endif
OS_LDFLAGS := -m elf_x86_64 -T $(P2_DIR)/linker.ld --gc-sections -s -z max-page-size=0x1000 -z noexecstack

OS_OBJS := \
	$(OS_BUILD)/boot.o \
	$(OS_BUILD)/drivers.o \
	$(OS_BUILD)/fbcon.o \
	$(OS_BUILD)/runtime.o \
	$(OS_BUILD)/smp.o \
	$(OS_BUILD)/cpupm.o \
	$(OS_BUILD)/kernel.o \
	$(OS_BUILD)/math.o \
	$(OS_BUILD)/matmul.o \
	$(OS_BUILD)/tokenizer.o \
	$(OS_BUILD)/transformer.o \
	$(OS_BUILD)/ctxshift.o \
	$(OS_BUILD)/usb2ps2.o \
	$(OS_BUILD)/xhci.o \
	$(OS_BUILD)/xhci_drivers_hid.o

# --- Phase 3: Pure x86-64 Mini-GPT Training & Inference Engine (32 KB ELF) ---
P3_DIR       := 03-minigpt-train
TRAIN_BUILD  := $(BUILD)/train
TRAIN_TARGET := $(BUILD)/asm-gpt-train
TRAIN_AFLAGS := -f elf64 -I$(SHARED_DIR)/ -I$(P3_DIR)/

TRAIN_OBJS := \
	$(BUILD)/syscalls.o \
	$(BUILD)/math.o \
	$(TRAIN_BUILD)/sgemm.o \
	$(TRAIN_BUILD)/kernels.o \
	$(TRAIN_BUILD)/model.o \
	$(TRAIN_BUILD)/tui.o \
	$(TRAIN_BUILD)/main.o

.PHONY: all inference test-math test-q4 check os os-qwen35 os-check os-iso os-iso-dual os-run isa-check train train-check check-all export-check qwen3-8b-check pretok-check long-prompt-check clean

all: inference $(TEST) os train

# --- Phase 1 Targets ---
inference: $(TARGET)

test-math: $(TEST)

$(BUILD):
	mkdir -p $(BUILD)

$(FAST_Q8_STAMP): | $(BUILD)
	rm -f $(BUILD)/.cfg_* $(BUILD)/.fast_q8_* && touch $@

$(CHAT_SESSIONS_STAMP): | $(BUILD)
	rm -f $(BUILD)/.chat_sessions_* && touch $@

$(BUILD)/%.o: $(SHARED_DIR)/%.asm $(SHARED_DIR)/constants.inc $(SHARED_DIR)/isa.inc $(FAST_Q8_STAMP) | $(BUILD)
	$(NASM) $(AFLAGS) $< -o $@

$(BUILD)/main.o: $(P1_DIR)/main.asm $(SHARED_DIR)/constants.inc $(SHARED_DIR)/isa.inc $(FAST_Q8_STAMP) | $(BUILD)
	$(NASM) $(AFLAGS) $< -o $@

$(BUILD)/pretok.o: $(SHARED_DIR)/unicode.inc

$(BUILD)/test_math.o: $(P1_DIR)/test_math.asm $(SHARED_DIR)/constants.inc $(FAST_Q8_STAMP) | $(BUILD)
	$(NASM) $(AFLAGS) $< -o $@

$(TARGET): $(P1_OBJS)
	$(LD) $(LDFLAGS) $(P1_OBJS) -o $@

$(TEST): $(TEST_OBJS)
	$(LD) $(LDFLAGS) $(TEST_OBJS) -o $@

$(BUILD)/test_q4.o: $(P1_DIR)/test_q4.asm $(SHARED_DIR)/constants.inc $(FAST_Q8_STAMP) | $(BUILD) q4-avx-guard
	$(NASM) $(AFLAGS) $< -o $@

$(TEST_Q4): $(TEST_Q4_OBJS) | q4-avx-guard
	$(LD) $(LDFLAGS) $(TEST_Q4_OBJS) -o $@

.PHONY: q4-avx-guard
q4-avx-guard:
	@test "$(AVX1)" != 1 -a "$(SSE2)" != 1 || { echo "test-q4 has no AVX1/SSE2 build (Q4 kernels need AVX2+FMA+F16C)" >&2; exit 2; }

test-q4: $(TEST_Q4)
	python3 scripts/test_q4.py --bin $(TEST_Q4)

check: $(TARGET)
	ls -la $(TARGET)
	file $(TARGET)
	readelf -d $(TARGET) || true
	wc -l $(SHARED_DIR)/*.asm $(SHARED_DIR)/*.inc $(P1_DIR)/*.asm

# --- Phase 2 Targets ---
$(OS_BUILD):
	mkdir -p $(OS_BUILD)

$(OS_BUILD)/%.o: $(P2_DIR)/%.asm $(P2_DIR)/os_constants.inc $(SHARED_DIR)/constants.inc $(SHARED_DIR)/isa.inc $(SHARED_DIR)/sse2_compat.inc $(FAST_Q8_STAMP) | $(OS_BUILD)
	$(NASM) $(OS_AFLAGS) $< -o $@

$(OS_BUILD)/fbcon.o: $(P2_DIR)/font8x8.inc

$(OS_BUILD)/boot.o $(OS_BUILD)/kernel.o: $(P2_DIR)/uefi_handoff.inc

$(OS_BUILD)/kernel.o: $(CHAT_SESSIONS_STAMP)

$(OS_BUILD)/math.o: $(SHARED_DIR)/math.asm $(SHARED_DIR)/isa.inc $(SHARED_DIR)/sse2_compat.inc $(FAST_Q8_STAMP) | $(OS_BUILD)
	$(NASM) $(OS_AFLAGS) $< -o $@

$(OS_BUILD)/matmul.o: $(SHARED_DIR)/$(MATMUL_SRC).asm $(SHARED_DIR)/constants.inc $(SHARED_DIR)/isa.inc $(FAST_Q8_STAMP) | $(OS_BUILD)
	$(NASM) $(OS_AFLAGS) $< -o $@

$(OS_BUILD)/tokenizer.o: $(SHARED_DIR)/tokenizer.asm $(SHARED_DIR)/constants.inc | $(OS_BUILD)
	$(NASM) $(OS_AFLAGS) $< -o $@

$(OS_BUILD)/ctxshift.o: $(SHARED_DIR)/ctxshift.asm $(SHARED_DIR)/constants.inc $(FAST_Q8_STAMP) | $(OS_BUILD)
	$(NASM) $(OS_AFLAGS) $< -o $@

# USB stack (refactored upstream): usb2ps2 + xhci + hid driver, include xhci.inc
USB_DIR    := $(SHARED_DIR)/usb
USB_AFLAGS := $(OS_AFLAGS) -I$(USB_DIR)

$(OS_BUILD)/usb2ps2.o: $(USB_DIR)/usb2ps2.asm $(USB_DIR)/xhci.inc | $(OS_BUILD)
	$(NASM) $(USB_AFLAGS) $< -o $@

$(OS_BUILD)/xhci.o: $(USB_DIR)/xhci.asm $(USB_DIR)/xhci.inc | $(OS_BUILD)
	$(NASM) $(USB_AFLAGS) $< -o $@

$(OS_BUILD)/xhci_drivers_hid.o: $(USB_DIR)/xhci_drivers_hid.asm | $(OS_BUILD)
	$(NASM) $(USB_AFLAGS) $< -o $@

$(OS_BUILD)/transformer.o: $(SHARED_DIR)/transformer.asm $(SHARED_DIR)/constants.inc $(SHARED_DIR)/isa.inc $(SHARED_DIR)/sse2_compat.inc $(FAST_Q8_STAMP) | $(OS_BUILD)
	$(NASM) $(OS_AFLAGS) $< -o $@

$(OS_ELF64): $(OS_OBJS) $(P2_DIR)/linker.ld
	$(OS_LD) $(OS_LDFLAGS) $(OS_OBJS) -o $@

$(OS_ELF): $(OS_ELF64)
	$(OBJCOPY) -O elf32-i386 $< $@

os: $(OS_ELF)

os-qwen35:
	$(MAKE) os MODEL_ARCH=qwen35

os-check: $(OS_ELF)
	ls -la $(OS_ELF)
	file $(OS_ELF)
	readelf -S $(OS_ELF)
	readelf -l $(OS_ELF)
	readelf -d $(OS_ELF) || true
	wc -l $(P2_DIR)/*.asm $(P2_DIR)/*.inc $(P2_DIR)/linker.ld

os-iso: $(OS_ELF)
	bash scripts/mkiso.sh "$(OS_ELF)" "$(MODEL)" "$(OS_ISO)" '$(CMDLINE)'

# Scan built binaries for instructions outside the selected baseline.
#   AVX1=1: Phase 1 + Phase 2 binaries against the AVX1 (Sandy Bridge) profile
#   SSE2=1: the Phase 2 kernel against the x86-64 SSE2 profile
# need-isa comes first, so a run without AVX1=1 / SSE2=1 stops before it rebuilds anything
ifeq ($(SSE2),1)
isa-check: need-isa $(OS_ELF)
	python3 scripts/check_isa.py --profile sse2 $(OS_ELF)
else
isa-check: need-isa $(TARGET) $(OS_ELF)
	python3 scripts/check_isa.py --profile avx1 $(TARGET) $(OS_ELF)
endif

.PHONY: need-isa
need-isa:
	@test "$(AVX1)" = 1 -o "$(SSE2)" = 1 || { echo "isa-check needs AVX1=1 or SSE2=1 (it scans the AVX1 / SSE2 binaries)" >&2; exit 2; }

# One ISO with a GRUB menu: MODEL on the default kernel (Qwen3) and MODEL2 on the qwen35 kernel
# (Qwen3.5-2B); needs a 4G+ VM
MODEL2  ?= models/qwen35-2b-q8_0-v3.asmbin
os-iso-dual:
	$(MAKE) os
	$(MAKE) os-qwen35
	KERNEL2=$(BUILD)/asm-llm-os-qwen35.elf MODEL2="$(MODEL2)" bash scripts/mkiso.sh $(BUILD)/asm-llm-os.elf "$(MODEL)" $(BUILD)/asm-llm-os-dual.iso '$(CMDLINE)'

os-run: $(OS_ELF)
	qemu-system-x86_64 -enable-kvm -cpu host -m $(RAM) -smp $(SMP) \
		-kernel $(OS_ELF) -initrd "$(MODEL)" \
		-append '$(CMDLINE)' -nographic

# --- Phase 3 Targets ---
$(TRAIN_BUILD):
	mkdir -p $(TRAIN_BUILD)

$(TRAIN_BUILD)/%.o: $(P3_DIR)/%.asm $(P3_DIR)/train_constants.inc $(SHARED_DIR)/constants.inc | $(TRAIN_BUILD)
	$(NASM) $(TRAIN_AFLAGS) $< -o $@

$(TRAIN_TARGET): $(TRAIN_OBJS)
	$(LD) $(LDFLAGS) $(TRAIN_OBJS) -o $@

train: $(TRAIN_TARGET)

# Phase 3 has its own AVX2 + FMA kernels; an AVX1 math.o would make a mixed, untested trainer
$(TRAIN_TARGET): | avx1-guard
.PHONY: avx1-guard
avx1-guard:
	@test "$(AVX1)" != 1 || { echo "Phase 3 (train) has no AVX1 build; build it without AVX1=1" >&2; exit 2; }

train-check: $(TRAIN_TARGET)
	ls -la $(TRAIN_TARGET)
	file $(TRAIN_TARGET)
	readelf -d $(TRAIN_TARGET) || true
	readelf -S $(TRAIN_TARGET)
	wc -l $(P3_DIR)/*.asm $(P3_DIR)/*.inc

check-all: check os-check train-check

# Compact Qwen3-8B shape/stride/untied-head contract; no large weights needed.
qwen3-8b-check:
	python3 scripts/test_qwen3_8b_geometry.py

# Exporter on fabricated checkpoints (no real weights): single file vs shards,
# tied lm_head.weight, untied lm_head (offset 112), engine loads the result.
export-check: $(TARGET) qwen3-8b-check
	python3 scripts/test_export.py --work $(BUILD)/export-test --engine $(TARGET)

# --pretok against the reference tokenizer (Hugging Face `tokenizers`; skipped
# without it) and the default against plain BPE, on a fabricated model.
pretok-check: $(TARGET)
	python3 scripts/test_pretok.py $(TARGET)

# Prompts of more than 8192 bytes (MAX_PROMPT_TOKENS) against a BPE in Python
# on the model's merge table, with and without --pretok; prompts of more than
# 8192 tokens refused. On a fabricated model.
long-prompt-check: $(TARGET)
	python3 scripts/test_long_prompt.py $(TARGET)

clean:
	rm -rf $(BUILD)

# ============================================================================
# DragonNova-LLM targets (CPU-first). Config: dragonnova/config.mk
# ============================================================================
-include dragonnova/config.mk

.PHONY: dragonnova dragonnova-run dragonnova-fetch dragonnova-os-run

dragonnova: all
	@echo "DragonNova-LLM build complete."

# Fetch + export the default model, then run CPU inference.
dragonnova-fetch:
	bash scripts/fetch-model.sh

dragonnova-run: $(TARGET)
	./$(TARGET) -m $(MODEL) -p "$(PROMPT)" -n $(NTOK) -t $(THREADS) -c $(CTX) --raw

# Boot the bare-metal DragonNova OS in QEMU.
dragonnova-os-run: $(OS_ELF)
	qemu-system-x86_64 -enable-kvm -cpu host -m $(RAM) -smp $(SMP) \
		-kernel $(OS_ELF) -initrd "$(MODEL)" -append '' -nographic

# ============================================================================
# Master targets: help / doctor / cpu / gpu-legacy
# ============================================================================
.DEFAULT_GOAL := help

.PHONY: help doctor cpu gpu-legacy

help:
	@echo "DragonNova-LLM — pure x86-64 assembly LLM engine (CPU-first fork of llm.asm)"
	@echo
	@echo "Layout:  shared/ (engine)  01 (cpu cli)  02 (bare-metal os)  03 (trainer)"
	@echo "         dragonnova/ (config+theme)  docs/ (teach)  00-engine/ (GPU, legacy)"
	@echo
	@echo "CPU targets:"
	@echo "  make all              build asm-llm + os + trainer"
	@echo "  make dragonnova       build + banner"
	@echo "  make dragonnova-run   run CPU inference (MODEL=, THREADS=, NTOK=)"
	@echo "  make dragonnova-os-run boot bare-metal OS in QEMU"
	@echo "  make dragonnova-fetch download+export Qwen3-0.6B"
	@echo "  make test-q4          Q4 matmul vs NumPy"
	@echo "  make check-all        build + verify all phases"
	@echo "  make install          install CLI (PREFIX=/usr/local, DESTDIR= for packaging)"
	@echo "  make uninstall        remove installed CLI"
	@echo "  ./bin/dragonnova ...  run the CLI (run|chat|bench|doctor|models|version)"
	@echo
	@echo "GPU (needs Ampere/Ada; NOT our SM120): make -C 00-engine TARGET=nvidia-ga10x"
	@echo "Docs: docs/ARCHITECTURE.md (start here), docs/cpu.md, docs/os.md, docs/gpu.md"

doctor:
	@echo "== DragonNova-LLM toolchain check =="
	@for t in nasm ld objcopy qemu-system-x86_64 python3; do \
	  if command -v $$t >/dev/null 2>&1; then echo "  ok   $$t -> $$(command -v $$t)"; \
	  else echo "  MISS $$t"; fi; done
	@python3 -c "import numpy" 2>/dev/null && echo "  ok   python3-numpy" || echo "  MISS python3-numpy (needed for test-q4)"
	@nasm -v 2>/dev/null || true
	@echo "== GPU =="
	@if command -v nvidia-smi >/dev/null 2>&1; then \
	  nvidia-smi --query-gpu=name,compute_cap,memory.total --format=csv,noheader; \
	  echo "  (SM120/Blackwell is NOT supported by 00-engine; use CPU targets)"; \
	else echo "  no nvidia-smi"; fi

cpu: all
gpu-legacy:
	@echo "GPU engine is legacy here (SM120 unsupported). See docs/gpu.md."
	@echo "On Ampere/Ada: make -C 00-engine TARGET=nvidia-ga10x"

# ============================================================================
# Install / uninstall — real Linux CLI package
#   make install                 -> /usr/local (bin, lib, share, man)
#   make install PREFIX=/opt/dn  -> /opt/dn
#   make install DESTDIR=/tmp/stage PREFIX=/usr  (packaging)
#   sudo make install            (system-wide)
# ============================================================================
PREFIX  ?= /usr/local
DESTDIR ?=
BINDIR  := $(DESTDIR)$(PREFIX)/bin
LIBDIR  := $(DESTDIR)$(PREFIX)/lib/dragonnova
DATADIR := $(DESTDIR)$(PREFIX)/share/dragonnova
MANDIR  := $(DESTDIR)$(PREFIX)/share/man/man1
BASHC   := $(DESTDIR)$(PREFIX)/share/bash-completion/completions
ZSHC    := $(DESTDIR)$(PREFIX)/share/zsh/site-functions

.PHONY: install uninstall install-check

install: $(TARGET)
	@echo "Installing DragonNova-LLM CLI to $(DESTDIR)$(PREFIX) ..."
	install -d "$(BINDIR)" "$(LIBDIR)" "$(DATADIR)/models" "$(MANDIR)" "$(BASHC)" "$(ZSHC)"
	install -m 0755 dragonnova/cli.py "$(LIBDIR)/cli.py"
	install -m 0755 $(TARGET)          "$(LIBDIR)/asm-llm"
	install -m 0755 bin/dragonnova   "$(BINDIR)/dragonnova"
	install -m 0644 docs/dragonnova.1 "$(MANDIR)/dragonnova.1"
	install -m 0644 completion/dragonnova.bash "$(BASHC)/dragonnova"
	install -m 0644 completion/dragonnova.zsh  "$(ZSHC)/_dragonnova"
	@if [ -f "$(MODEL)" ]; then \
	  echo "  bundling model $(MODEL)"; \
	  install -m 0644 "$(MODEL)" "$(DATADIR)/models/"; \
	else echo "  (no model bundled; run: make dragonnova-fetch)"; fi
	@echo "Installed. Try: dragonnova doctor && dragonnova run --raw -p 'Hello'"

uninstall:
	@echo "Removing DragonNova-LLM CLI from $(DESTDIR)$(PREFIX) ..."
	rm -f  "$(BINDIR)/dragonnova"
	rm -rf "$(LIBDIR)"
	rm -f  "$(MANDIR)/dragonnova.1"
	rm -f  "$(BASHC)/dragonnova"
	rm -f  "$(ZSHC)/_dragonnova"
	rm -f  "$(DATADIR)/models/qwen3-0.6b-q8_0.asmbin"
	-rmdir  "$(DATADIR)/models" "$(DATADIR)" 2>/dev/null || true
	@echo "Done (per-user models in ~/.local/share/dragonnova were kept)."

install-check: install
	@echo "== post-install check =="
	"$(BINDIR)/dragonnova" version
	"$(BINDIR)/dragonnova" doctor || true

# ============================================================================
# Distribution — build a relocatable, installable release tarball
#   make dist            -> dist/dragonnova-2.1.0-x86_64.tar.gz (+ SHA256)
#   The tarball contains a PREFIX-style tree (bin/lib/share) you can extract
#   anywhere and run directly, or `make install` from.
# ============================================================================
DISTNAME := dragonnova-$(shell python3 -c 'import re;print(re.search(r"VERSION = \"([^\"]+)\"",open("dragonnova/cli.py").read()).group(1))' 2>/dev/null || echo 2.1.0)-x86_64
DISTDIR  := dist/$(DISTNAME)

.PHONY: dist dist-clean

dist: $(TARGET)
	@echo "Building distribution $(DISTNAME) ..."
	rm -rf dist && mkdir -p "$(DISTDIR)/bin" "$(DISTDIR)/lib/dragonnova" \
		"$(DISTDIR)/share/dragonnova/models" "$(DISTDIR)/share/man/man1" \
		"$(DISTDIR)/share/bash-completion/completions" "$(DISTDIR)/share/zsh/site-functions"
	cp dragonnova/cli.py            "$(DISTDIR)/lib/dragonnova/cli.py"
	cp $(TARGET)                    "$(DISTDIR)/lib/dragonnova/asm-llm"
	cp bin/dragonnova               "$(DISTDIR)/bin/dragonnova"
	cp docs/dragonnova.1            "$(DISTDIR)/share/man/man1/dragonnova.1"
	cp completion/dragonnova.bash   "$(DISTDIR)/share/bash-completion/completions/dragonnova"
	cp completion/dragonnova.zsh    "$(DISTDIR)/share/zsh/site-functions/_dragonnova"
	cp README.md LICENSE            "$(DISTDIR)/"
	@if [ -f "$(MODEL)" ]; then cp "$(MODEL)" "$(DISTDIR)/share/dragonnova/models/"; fi
	tar -C dist -czf "dist/$(DISTNAME).tar.gz" "$(DISTNAME)"
	(cd dist && sha256sum "$(DISTNAME).tar.gz" > "$(DISTNAME).tar.gz.sha256")
	@echo "Done: dist/$(DISTNAME).tar.gz"
	@ls -lh "dist/$(DISTNAME).tar.gz" | awk '{print "  size:", $$5}'
	@cat "dist/$(DISTNAME).tar.gz.sha256"

dist-clean:
	rm -rf dist
