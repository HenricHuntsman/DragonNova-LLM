# DragonNova Multilingual Initiative — Planning Document

**Date:** 2026-12-06 12:05 UTC  
**Purpose:** Plan Russian-language and international documentation support  
**Status:** Planning phase (no implementation yet)

---

## Vision

Enable Australian and Russian-speaking developers to collaborate on DragonNova by providing:
- 🇬🇧 English as primary documentation (existing)
- 🇷🇺 Russian-language documentation (new)
- 🌍 Framework for future languages (German, Mandarin, etc.)
- **Shared inference engines** (no code duplication)
- **Professional technical terminology** (reviewed by native speakers)

---

## Motivation

### Why Now?
1. **Community connection** — Alexey Supranovich (alesha-pro) provided technical guidance on SM120 support
2. **Open-source collaboration** — International developers should exchange ideas freely
3. **Accessibility** — Russian-speaking developers should access documentation in their language
4. **Gratitude** — Formal acknowledgment of upstream (llm.asm) contributions

### Why This Approach?
- ✅ Shared inference engines (no maintenance burden)
- ✅ Localized documentation (English + Russian)
- ✅ Localized UI (CLI + Studio interface)
- ✅ Extensible framework (future languages)
- ✅ No code changes required initially

---

## Scope Definition

### PHASE 1: Documentation (This Week)

**Files to Create/Translate:**
1. ✅ README.ru.md (Russian README)
2. ✅ INSTALL.ru.md (Installation guide in Russian)
3. ✅ docs/ARCHITECTURE.ru.md (Architecture guide in Russian)
4. ✅ docs/gpu.ru.md (GPU documentation in Russian)
5. ✅ docs/CONTRIBUTING.ru.md (Contribution guidelines in Russian)

**Approach:**
- Translate English documentation to Russian
- **Review by native Russian speakers** (technical accuracy)
- Preserve technical terminology from upstream (llm.asm)
- Link bidirectionally (English ↔ Russian)

**Effort:** 20-30 hours (translation + review)

### PHASE 2: CLI Interface (Next Week)

**Current Status:**
- CLI help currently in English only
- `dragonnova --help` returns English text

**Planned Changes:**
1. Detect system locale (`LANG` environment variable)
2. Load localized help strings from `dragonnova/i18n/`
3. Support `--language` flag (`dragonnova --help --language ru`)
4. Ship with English + Russian strings

**Effort:** 10-15 hours (string extraction + locale support)

### PHASE 3: Studio Interface (Future)

**Current Status:**
- DragonNova-Studio (Python TUI) has hardcoded English prompts
- Separate repository (not in DragonNova-LLM)

**Planned Changes:**
1. Extract all UI strings to translation files
2. Add locale detection
3. Support `--language` flag
4. Ship with English + Russian translations

**Effort:** 20-30 hours (UI string extraction + locale support)

**Timeline:** Post-v2.1 release (after GPU optimization complete)

---

## Implementation Plan

### PHASE 1A: Invitation to Community (This Week)

**Action 1: Formal Announcement**
```markdown
# DragonNova Multilingual Initiative

🇬🇧 We are launching Russian-language documentation for DragonNova to make 
the project accessible to developers worldwide. This is a gesture of friendship 
and respect for the international open-source AI community.

🇷🇺 Мы запускаем документацию на русском языке для DragonNova, чтобы сделать 
проект доступным для разработчиков по всему миру. Это жест дружбы и уважения 
к международному сообществу разработчиков с открытым исходным кодом.

We invite native Russian speakers to review technical terminology and 
provide feedback on translation accuracy.
```

**Where to Post:**
- GitHub Issues (new issue: "Russian Documentation Initiative")
- GitHub Discussions (new discussion)
- Link to upstream (alesha-pro/llm.asm) for visibility

**Invitation Message:**
```
Dear Russian-speaking developers and @alesha-pro,

We are initiating Russian-language documentation for DragonNova-LLM as a 
gesture of friendship and to enable broader international collaboration on 
AI research.

We invite native Russian speakers to:
1. Review technical terminology accuracy
2. Suggest improvements to translations
3. Help ensure documentation quality

Please comment on this issue or discussions if interested.

Привет русскоговорящим разработчикам и @alesha-pro,

Мы начинаем инициативу русскоязычной документации для DragonNova-LLM 
как жест дружбы и для расширения международного сотрудничества 
в исследованиях искусственного интеллекта.

Мы приглашаем русскоговорящих разработчиков:
1. Проверить точность технической терминологии
2. Предложить улучшения переводов
3. Помочь обеспечить качество документации

Пожалуйста, оставьте комментарий, если вы заинтересованы.
```

### PHASE 1B: Documentation Translation (1-2 Weeks)

**Timeline:**
- Day 1-2: Machine translation (DeepL or similar) of key documents
- Day 3-5: Professional review and terminology adjustment
- Day 6-7: Native speaker review and final edits
- Day 8: Commit to repository

**Files Priority:**

| Priority | File | English | Status | Effort |
|----------|------|---------|--------|--------|
| **High** | README.ru.md | README.md | Pending | 2 hours |
| **High** | INSTALL.ru.md | INSTALL.md | Pending | 1.5 hours |
| **High** | docs/gpu.ru.md | docs/gpu.md | Pending | 2 hours |
| **Medium** | docs/ARCHITECTURE.ru.md | docs/ARCHITECTURE.md | Pending | 4 hours |
| **Medium** | docs/CONTRIBUTING.ru.md | CONTRIBUTING.md | Pending | 1.5 hours |
| **Low** | docs/CONFIG.ru.md | docs/CONFIG.md | Pending | 1.5 hours |
| **Low** | Competitive docs (10 files) | Various | Pending | 10-15 hours |

**Total Effort:** 20-30 hours (Phase 1)

### PHASE 2A: CLI i18n Setup (1-2 Weeks)

**Directory Structure:**
```
dragonnova/
├── i18n/
│   ├── en.json          # English strings
│   ├── ru.json          # Russian strings
│   └── de.json          # German (future)
├── cli.py               # Modified to support i18n
└── config.py            # Locale detection
```

**Example Implementation:**
```python
# dragonnova/i18n.py
import json
import os
from pathlib import Path

class I18n:
    def __init__(self, language='en'):
        lang_file = Path(__file__).parent / 'i18n' / f'{language}.json'
        with open(lang_file) as f:
            self.strings = json.load(f)
    
    def get(self, key):
        return self.strings.get(key, f'[{key}]')

# dragonnova/cli.py
def main():
    language = os.environ.get('LANG', 'en').split('_')[0]
    if language not in ['en', 'ru']:
        language = 'en'
    
    i18n = I18n(language)
    print(i18n.get('welcome_message'))
```

**Effort:** 10-15 hours (Phase 2)

### PHASE 2B: Documentation Linking (1 Week)

**At top of English docs:**
```
[🇷🇺 Версия на русском](README.ru.md) | [Other Languages...](docs/LANGUAGES.md)
```

**At top of Russian docs:**
```
[🇬🇧 English Version](README.md) | [Другие языки...](docs/LANGUAGES.md)
```

**Create:** `docs/LANGUAGES.md`
```markdown
# DragonNova — Available Languages

| Language | Status | Documents |
|----------|--------|-----------|
| English 🇬🇧 | ✅ Primary | README, Installation, Architecture, ... |
| Russian 🇷🇺 | ✅ Supported | README, Installation, Architecture, ... |
| German 🇩🇪 | ⏳ Planned | (contributions welcome) |
| Mandarin 中文 | ⏳ Planned | (contributions welcome) |

## Contributing Translations

We welcome translations in any language. Please:
1. Use DeepL or professional translator for initial draft
2. Have native speaker review for accuracy
3. Submit as PR to docs/[LANGUAGE].md files
```

---

## Technical Considerations

### No Code Duplication
✅ **Shared binary:** All languages use same `asm-llm` binary  
✅ **Shared models:** All languages load same `.asmbin` model files  
✅ **Shared GPU kernels:** All languages use same SM120 PTX code  
✅ **Only UI/docs differ:** Strings and documentation only

### Maintainability
✅ **Centralized i18n:** All strings in `dragonnova/i18n/*.json`  
✅ **Professional review:** Native speakers validate terminology  
✅ **Version sync:** Russian docs track English docs  
✅ **Tools available:** GitHub can automatically track translation gaps

### Quality Assurance
✅ **Technical review:** Verify compiler flags, build commands, etc.  
✅ **Cultural review:** Ensure natural phrasing (not literal translation)  
✅ **Testing:** Test CLI with `LANG=ru_RU ./dragonnova --help`  
✅ **Community feedback:** Invite corrections from users

---

## Community Engagement

### Letter to Alexey Supranovich

```
Subject: DragonNova Russian-Language Documentation Initiative

Dear Alexey (@alesha-pro),

Thank you for your technical guidance on SM120 Blackwell support. Your 
llm.asm project has been an inspiration for our work on GPU inference engines.

As a gesture of friendship and to support international collaboration, we are 
initiating Russian-language documentation for DragonNova-LLM. This will make 
the project accessible to Russian-speaking developers and enable knowledge 
exchange between Australian and Russian AI research communities.

We would greatly appreciate if you or other native Russian speakers could 
review our terminology and translations to ensure accuracy. We will credit 
all contributors to the Russian documentation.

Best regards,
Henric (@HenricHuntsman)

---

Уважаемый Алексей (@alesha-pro),

Спасибо за вашу техническую помощь по поддержке Blackwell SM120. Ваш проект 
llm.asm стал вдохновением для нашей работы над движками GPU-вывода.

В знак дружбы и для поддержки международного сотрудничества мы инициируем 
документацию на русском языке для DragonNova-LLM. Это сделает проект 
доступным для русскоговорящих разработчиков и позволит обмениваться 
знаниями между австралийским и русским сообществами исследований ИИ.

Мы были бы благодарны, если бы вы или другие носители русского языка 
могли проверить нашу терминологию и переводы на точность. Мы упомянем всех 
авторов русской документации.

С лучшими пожеланиями,
Henric (@HenricHuntsman)
```

### Where to Request Help
1. GitHub Issues (tag: `documentation`, `russian`)
2. GitHub Discussions (new discussion: "Russian Documentation Help Needed")
3. Upstream (alesha-pro/llm.asm) issues (reference our initiative)
4. Local communities (Rust/Python/AI communities in Russian-speaking regions)

---

## Success Criteria

### PHASE 1 (Documentation)
- ✅ Core documentation translated to Russian
- ✅ Native speaker review completed
- ✅ Bidirectional links added
- ✅ Quality checked (terminology, phrasing)
- ✅ Committed to repository

### PHASE 2 (CLI i18n)
- ✅ CLI supports `--language` flag
- ✅ Locale auto-detection works
- ✅ English and Russian strings complete
- ✅ Help text tested in both languages
- ✅ Committed to repository

### PHASE 3 (Studio)
- ✅ All UI strings extracted
- ✅ Studio supports `--language` flag
- ✅ English and Russian UI complete
- ✅ Tested on multiple platforms
- ✅ Committed to DragonNova-Studio repository

### Community Impact
- ✅ Russian-speaking developers can use DragonNova
- ✅ Positive feedback from international community
- ✅ Potential contributors from Russia
- ✅ Examples of successful open-source collaboration

---

## Timeline Recommendation

### **NOW (This Session):**
- 🔄 Approve multilingual initiative (this plan)
- 📝 Draft invitation message to community
- 🤝 Invite native Russian speakers to participate

### **Week 1 (Starting 2026-12-13):**
- 🌍 Post invitation to GitHub Issues & Discussions
- 📧 Send direct message to Alexey & Russian community
- 🔍 Receive interest/volunteers

### **Week 2-3 (Starting 2026-12-20):**
- 🗣️ Coordinate with native speakers
- 📝 Translate core documentation
- ✅ Review & edit translations

### **Week 4 (Starting 2026-12-27):**
- 🔧 Implement CLI i18n support
- 🧪 Test all languages
- 📦 Commit Phase 1 & 2 to repository

### **Month 2:**
- 🎨 Translate Studio interface (separate repo)
- 🌍 Add additional languages (German, Mandarin, etc.)
- 🎉 Celebrate international launch

---

## Risk Assessment

| Risk | Probability | Impact | Mitigation |
|------|-------------|--------|-----------|
| **Poor translation quality** | Medium | Medium | Native speaker review required |
| **Terminology inconsistency** | Medium | Low | Reference upstream (llm.asm) terminology |
| **Maintenance burden** | Low | Medium | Automated tools to track translation gaps |
| **Contributor burnout** | Low | Low | Rotate reviewers, set realistic timeline |
| **Community misunderstanding** | Low | Low | Clear communication of scope & timeline |

---

## Budget & Resources

### Time Investment
- **Phase 1 (Docs):** 20-30 hours
- **Phase 2 (CLI):** 10-15 hours
- **Phase 3 (Studio):** 20-30 hours
- **Community coordination:** 5-10 hours
- **Total:** ~60-85 hours over 2-3 months

### Personnel
- **Lead (Henric):** Coordination, planning, review
- **Translators:** 1-2 native Russian speakers (volunteer)
- **Technical reviewers:** Verify accuracy of technical terms
- **Community:** Alexey Supranovich (optional guidance)

### No Financial Cost
- ✅ All work volunteer (open-source)
- ✅ No translation services paid
- ✅ Community-driven approach
- ✅ Tools are free (GitHub, DeepL API optional)

---

## Conclusion

**This initiative will:**
- 🌍 Make DragonNova accessible to Russian-speaking developers
- 🤝 Strengthen international collaboration on AI research
- 🎓 Build bridges between Australian and Russian communities
- 📚 Set example for other languages and regions
- ✨ Demonstrate open-source values of inclusivity

**No repository changes required yet** — This is a planning document only.

**Next step:** Approve this plan and proceed with community invitation.

---

**Document Status:** 📋 Planning (awaiting approval)  
**Last Updated:** 2026-12-06 12:05 UTC  
**Author:** Henric (@HenricHuntsman)  
**Community:** Invited to collaborate
