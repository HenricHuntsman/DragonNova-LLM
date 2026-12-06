# OpenCode + DragonNova

Drive DragonNova / local models from [OpenCode](https://opencode.ai) using the
Ollama backend that DragonNova-Studio already speaks to.

## 1. Serve a model
Either use Ollama directly:
```bash
ollama serve
ollama pull qwen2.5-coder:7b      # or your DragonBridge model
```
…or launch DragonNova-Studio and pick the Ollama backend:
```bash
cd ~/DragonNova-Studio && ./studio
/backend ollama
/model qwen2.5-coder:7b
```

## 2. Point OpenCode at it
Copy this directory's `opencode.json` to your project (or `~/.config/opencode/`),
then edit the `models` map to match what you have pulled (`ollama list`).

## 3. Run
```bash
opencode
# pick "Ollama (local) / DragonNova-DragonBridge (local)" in the model picker
```

## Notes
- Ollama exposes an OpenAI-compatible endpoint at `http://127.0.0.1:11434/v1`;
  the config uses `@ai-sdk/openai-compatible` so no cloud key is needed.
- The pure-assembly DragonNova CPU engine (`dragonnova run/chat`) is a separate,
  single-model path; OpenCode needs an OpenAI-compatible server, which Ollama
  provides. Use the Studio Ollama backend for multi-model / any-GGUF work.
- No telemetry, no API keys — everything stays on localhost.