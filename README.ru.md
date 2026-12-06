# DragonNova-LLM

**Экспериментальный локальный стек LLM на основе llm.asm.**

[English](README.md) · Русский

Перевод требует проверки носителями русского языка.

> Собственный форк DragonNova [`alesha-pro/llm.asm`](https://github.com/alesha-pro/llm.asm)
> (MIT, автор оригинала признан). Та же философия нулевого раздутия — но ниже приведены ранее опубликованные результаты проекта; для сравнения необходимы одинаковые условия.

Новичок? Прочитайте **[docs/ARCHITECTURE.ru.md](docs/ARCHITECTURE.ru.md)** (пошаговый разбор кода),
**[PROJECT.md](PROJECT.md)** (структура проекта), и документацию модулей:
[cpu](docs/cpu.ru.md) · [os](docs/os.ru.md) · [gpu](docs/gpu.ru.md).
Смотрите **[ATTRIBUTION.md](ATTRIBUTION.md)** для точного разбора upstream vs DragonNova
(какая часть — исходный код MIT и что добавил этот форк).

---

## Наша машина (реальная цель)

| Компонент | Параметры |
|---|---|
| CPU | AMD Ryzen 5 5600XT — 6C / 12T, AVX2 + FMA, 4.76 GHz |
| RAM | 64 GB (62 GiB используется) |
| GPU | **NVIDIA RTX 5060 Ti 16 GB — Blackwell, compute 12.0 (SM120), GB206** |
| Драйвер / CUDA | 595.104.02 · CUDA 13.2 |
| ОС | Pop!_OS 26.04 LTS · kernel 7.2.15 |
| Инструментарий | `ptxas-blackwell` + libcuda (без nvcc, без PyTorch) |

В исходном проекте llm.asm уже реализована поддержка Blackwell SM120 для плотных моделей Qwen3 под Linux на основе SASS (PR #132; [описание портирования](https://github.com/alesha-pro/llm.asm/blob/ac8685a0aa4b676d90ecd4ad006153501ab0cf0c/00-engine/PORTING_SM120.md)). Авторы проверили её на RTX 5090. DragonNova сохраняет отдельную экспериментальную реализацию PTX с использованием libcuda. Проверка SASS на RTX 5060 Ti и сравнительные испытания ещё не завершены.

---

## Что действительно работает здесь

| Путь | Статус | Результат |
|---|---|---|
| **CPU вывод** — Qwen3-0.6B Q8_0, чистый NASM | ✅ | **43–62 токен/сек** (лучший результат 2 потока, 61.6) |
| **Численные ядра** — `test_math.py` vs NumPy | ✅ | **ВСЕ ПРОЙДЕНЫ** (< 1e-6 абс/отн) |
| **Q4_K ядро квантования** — `make test-q4` vs FP32 | ✅ | **ВСЕ ПРОЙДЕНЫ** (rel_err ~1e-7, точное разделение битов) |
| **GPU SM120 ядра** — 11 ручно написанных PTX ядер | ✅ | **11 / 11 ПРОЙДЕНЫ** |
| **GPU полный 28-слойный forward** (реальные веса) | ✅ | косинусное сходство **1.0** с эталоном CPU, 0.969 с движком; побитовое совпадение не доказано |
| **GPU мультитокен** (KV кэш + RoPE на позицию + причинная маска) | ✅ | совпадает с движком (16) |
| **GPU автоэргодическое поколение** | ✅ | **точное совпадение** с движком жадного выбора |
| **GPU текст-вход / текст-выход чат** (`./gpu-chat`) | ✅ | связный текст, ~6.7 токен/сек |
| **Поддерживаемые модели** (Ollama backend, GPU + 64 GB RAM) | ✅ | ~100 токен/сек на 7B модели |
| **Bare-metal CPU ОС** (Multiboot) | ✅ | загружается в QEMU/KVM (BIOS текст) |
| **Mini-GPT тренер** | ✅ | собирается, потеря 3.31 → 0.49 |
| UEFI GOP framebuffer (графика) | ⚠️ | BIOS текст работает; UEFI GOP загрузка зависает на GRUB |
| Флагманская 35B-A3B | ❌ | требует ≥ 24 GB VRAM (у нас есть 16 GB) |

**Честное примечание о скорости GPU:** путь SM120 — это веха *корректности*, а не еще
прирост скорости. 28-слойный forward M=1 (~196 крошечных запусков ядра/токен, узкое место требует профилирования)
доминирует на ~6.7 токен/сек. Реальные ускорения нужны слитые/пакетные ядра matmul — будущая работа.

---

## Быстрый старт

### Установка как настоящий Linux CLI
```bash
make install                       # -> /usr/local (bin/dragonnova, lib, man page, model)
dragonnova doctor                  # проверка движка + модели + инструментария
dragonnova run --raw -p "Столица Франции" -n 32
dragonnova chat -t 2               # интерактивный многооборотный чат
dragonnova bench                   # декодирование токен/сек на 1/2/4/6/8/12 потоков
sudo make uninstall                # удалить (сохраняет пользовательские модели)
```
`make install PREFIX=/opt/dn` или `DESTDIR=/tmp/stage` для упаковки. CLI — это
stdlib-only Python; движок — это статически скомпонованный бинарный файл `asm-llm`. Конфиг
находится в `~/.config/dragonnova/config`; модели в `~/.local/share/dragonnova/`.
Смотрите `man dragonnova`.

### CPU (чистый ассемблер, без эмулятора)
```bash
make all                 # собирает build/asm-llm, asm-llm-os.elf, asm-gpt-train
./build/asm-llm -m models/qwen3-0.6b-q8_0.asmbin -p "Привет" -n 64 -t 4
```

### GPU (SM120, пройденный с нуля PTX — текст входа / текст выхода)
```bash
cd 00-engine/spike-sm120
./run-all.sh             # 11/11 ядер + forward + мультитокен + поколение
./gpu-chat "Столица Франции"
# gpu> . Столица Франции также является столицей Республики Франция...
```

### Дополнительный сервер Ollama для поддерживаемых моделей (Ollama, GPU + RAM)
```bash
cd ../DragonNova-Studio && ./studio
/backend ollama
/model qwen2.5-coder:7b
```

### Bare-metal ОС в QEMU
```bash
qemu-system-x86_64 -enable-kvm -cpu host -m 2G -smp 4 \
    -kernel build/asm-llm-os.elf -initrd models/qwen3-0.6b-q8_0.asmbin -nographic
```

---

## Лицензия

DragonNova-LLM наследует лицензию MIT от оригинального проекта llm.asm.
Новые компоненты (SM120 GPU путь, CLI, тренер) также лицензированы под MIT.

**Оригинальный автор:** Alexey Supranovich (@alesha-pro)  
**Форк / расширения:** Henric (@HenricHuntsman)

---

## Дальнейшие шаги

🌍 **Добро пожаловать на русском!**

Если у вас есть вопросы:
1. Смотрите [docs/INSTALL.ru.md](docs/INSTALL.ru.md) для подробного руководства по установке
2. Смотрите [docs/gpu.ru.md](docs/gpu.ru.md) для документации GPU
3. Смотрите [docs/CONTRIBUTING.ru.md](docs/CONTRIBUTING.ru.md) для рекомендаций по вкладам
4. Откройте проблему (Issue) на GitHub, если что-то не работает

**Благодарности:**
- Alexey Supranovich (@alesha-pro) за llm.asm и руководство SM120 Blackwell
- Русскоязычной разработчической общине за помощь в переводе и отзывы

Спасибо за интерес к DragonNova! 🚀
