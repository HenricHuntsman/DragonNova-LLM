# Windows local LLM research — 2026-12-09

## Purpose
Inventory and benchmark locally installed Ollama models on Windows, without redistributing weights or automatically downloading anything. This is a separate backend from the native DragonNova PTX/SASS engine. Do not compare their speeds without matched models, quantization, prompt, context and measurement method.

## Run
From repository root in Windows PowerShell:
```powershell
.\scripts\windows-local-llm.ps1
# Substitute exact installed model names from the inventory:
.\scripts\windows-local-llm.ps1 -Model 'qwen2.5-coder:7b' -Runs 3 -Tokens 64
```
Ollama must already be installed and running at 127.0.0.1:11434. The first command lists models only; the second generates text locally and reports timing. No model downloads or writes by the script itself; Ollama and Windows may still perform normal disk I/O. Models are unloaded after each run, so load time is separate from decode throughput. Do not run simultaneous model pulls or upgrades during measurement.

## Candidate models (not confirmed installed)
- Qwen2.5-Coder 7B: coding baseline.
- Qwen3 0.6B: small-model reference; match quantization before comparing with native engine.
- Larger models: evaluate only after checking available VRAM, RAM, context and model license.

## Evidence to capture
Record the exact model digest, Ollama version, OS build, NVIDIA driver, GPU, VRAM usage and power; collect three runs and report median decode rate plus actual generated-token count. GPU acceleration is not established by the API timing alone: inspect `ollama ps` during generation and `nvidia-smi` separately. Never publish private prompts, access tokens, local paths or model weights without review and license checks.

## Status
Script added for review. Windows execution and performance results pending; no new native engine compatibility claims. Preserve the upstream attribution and existing Linux benchmarks.
