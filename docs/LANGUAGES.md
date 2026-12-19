# DragonNova-LLM — Available Languages

🌍 **DragonNova supports documentation and interface in multiple languages.**

| Language | Status | Documents |
|----------|--------|-----------|
| 🇬🇧 **English** | ✅ **Primary** | [README](../README.md) · [Install](INSTALL.md) · [GPU](gpu.md) · [Architecture](ARCHITECTURE.md) · [Contributing](../CONTRIBUTING.md) |
| 🇷🇺 **Russian** | ✅ **Supported** | [README](../README.ru.md) · [Install](INSTALL.ru.md) · [GPU](gpu.ru.md) · [Architecture (English)](ARCHITECTURE.md) · [Contributing](CONTRIBUTING.ru.md) |
| 🇩🇪 German | ⏳ Planned | (contributions welcome) |
| 🇨🇳 Mandarin | ⏳ Planned | (contributions welcome) |
| 🇰🇷 Korean | ⏳ Planned | (contributions welcome) |

---

## How to Choose Your Language

### Quick Start by Language

**English:**
```bash
# View README
cat README.md

# Install
cd /workspaces/DragonNova-LLM
make install PREFIX=$HOME/.local
```

**Russian (Русский):**
```bash
# Просмотрите README
cat README.ru.md

# Установка
cd /workspaces/DragonNova-LLM
make install PREFIX=$HOME/.local
```

---

## Contributing Translations

We welcome translations in any language! 

### How to Contribute a New Language

1. **Choose a language** (German, Mandarin, Korean, etc.)
2. **Translate core documents:**
   - `README.[LANG].md` (project overview)
   - `docs/INSTALL.[LANG].md` (installation guide)
   - `docs/gpu.[LANG].md` (GPU documentation)
   - `docs/ARCHITECTURE.[LANG].md` (architecture guide)
   - `docs/CONTRIBUTING.[LANG].md` (contribution guidelines)

3. **Quality assurance:**
   - Have native speakers review for accuracy
   - Check technical terminology
   - Verify links and formatting
   - Test all code examples

4. **Submit as Pull Request:**
   - Add new files: `README.[LANG].md`, `docs/INSTALL.[LANG].md`, etc.
   - Update this file: `docs/LANGUAGES.md`
   - Include native speaker review in PR description

5. **Maintenance:**
   - Keep translations in sync with English updates
   - Fix typos and improve clarity based on user feedback
   - Credit all contributors

---

## Translation Guidelines

### Terminology

- **Keep technical terms consistent** with upstream (llm.asm)
- **Use industry-standard translations** for AI/GPU concepts
- **Preserve command names** (don't translate `dragonnova`, `asm-llm`, etc.)
- **Link to English docs** for complex technical sections if needed

### Format and Style

- Follow the same structure as English documents
- Use clear, natural language (not literal translation)
- Include code examples unchanged
- Add bidirectional language links at the top of each document

Example header:
```
# DragonNova-LLM

[🇬🇧 English Version](README.md) | [Other Languages](docs/LANGUAGES.md)

[Description in target language...]
```

### Common Translations

| English | Russian | German | Notes |
|---------|---------|--------|-------|
| Installation | Установка | Installation | Use for section headers |
| GPU | GPU | GPU | Keep as-is (technical term) |
| Kernel | Ядро | Kern | In context: "GPU kernel" |
| Quantization | Квантование | Quantisierung | AI-specific term |
| Inference | Вывод | Inferenz | Model inference |
| Performance | Производительность | Leistung | Speed/throughput |

---

## Current Translation Status

### Phase 1: Documentation (This Week)
- ✅ README.ru.md — Russian README
- ✅ docs/INSTALL.ru.md — Russian installation guide
- ✅ docs/gpu.ru.md — Russian GPU documentation
- Russian architecture guide planned. The link currently opens the English guide.
- ✅ docs/CONTRIBUTING.ru.md — Russian contribution guide

**Status:** 5/5 core documents complete (Russian Phase 1 done)

### Phase 2: CLI Internationalization (Next Week)
- ⏳ Add `--language` flag to `dragonnova` CLI
- ⏳ Support locale auto-detection (`LANG` environment variable)
- ⏳ Create `dragonnova/i18n/` with English + Russian strings

**Status:** Planning phase

### Phase 3: Studio Interface (Month 2)
- ⏳ Extract UI strings from DragonNova-Studio
- ⏳ Support `--language` flag in Studio interface
- ⏳ Create translations for Studio UI

**Status:** Future work

---

## Credits

### Russian Translation Contributors
- Primary: Henric Huntsman (@HenricHuntsman)
- Review: (Awaiting community volunteers)

**How to get credited:** Contribute translations and you'll be listed here!

---

## Questions or Suggestions?

- 💬 Open an issue on [GitHub](https://github.com/HenricHuntsman/DragonNova-LLM/issues)
- 🌐 Check the [multilingual initiative](MULTILINGUAL_INITIATIVE.md) for details
- 🤝 Comment on [Issue #1](https://github.com/HenricHuntsman/DragonNova-LLM/issues/1) if interested in helping

Thank you for making DragonNova accessible to developers worldwide! 🚀
