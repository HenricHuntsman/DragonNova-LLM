# Модуль: Движок GPU (`00-engine/`) — двойные пути для Ampere/Ada (SASS) и Blackwell (PTX)

## Обзор

Этот форк предоставляет **два независимых пути GPU вывода**:
1. **Upstream SASS** (`00-engine/kernels/sm86/*`) — Ampere (SM86), Ada (SM89); upstream также поддерживает SM120 для плотных моделей Qwen3 под Linux
2. **DragonNova PTX** (`00-engine/spike-sm120/`) — Blackwell (SM120) только

Оба выполняют вывод LLM с **отсутствием CUDA toolkit, отсутствием драйвера shim, отсутствием libc** — только
libcuda для управления устройством. SASS — это ручно собранный машинный код; PTX — это ручно написанный
и скомпилированный с помощью `ptxas-blackwell -arch=sm_120`.

---

## Upstream движок SASS (`00-engine/kernels/sm86/`)

Старые бинарные файлы SM86/SM89 несовместимы с Blackwell. В upstream доступна отдельная сборка SM120 для плотных моделей Qwen3 под Linux, проверенная на RTX 5090 ([описание](https://github.com/alesha-pro/llm.asm/blob/ac8685a0aa4b676d90ecd4ad006153501ab0cf0c/00-engine/PORTING_SM120.md)). Проверка на RTX 5060 Ti ещё не завершена.

### Расположение
| Путь | Задача |
|---|---|
| `targets/*.mk` | манифест GPU (sm86/sm89, драйвер, архитектура SASS) |
| `kernels/sm86/dense` | Llama/Qwen SASS ядра (158 ручно написанных) |
| `kernels/sm86/qwen35-moe` | Qwen3.5 MoE + DeltaNet (экспериментальный) |
| `kernels/sm86/multi-arch` | поддержка многомодельности |
| `runtime/cli/` | `asm-llm` фасад: GGUF → план → выполнение backend |
| `runtime/http-server` | совместимый с OpenAI сервер вывода |
| `baremetal/` | загрузчик UEFI + драйвер GA10x GPU + крошечная ОС (harness агента) |
| `tools/sass-toolchain/` | Python SASS ассемблер/дизассемблер/аудитор опасности |

### Пути Host → GPU
- **Linux**: `gguf.inc` анализ → `plan.inc` план VRAM → `gpu_model_init` → NVRM
  ioctl → загрузка весов DMA → граф QMD → отправка pushbuffer → doorbell
  (`kernels/sm86/dense/main.asm:1`).
- **Bare metal**: `loader.asm` запись UEFI → `gpu_probe` → **M1** холодный старт GSP-RM
  firmware (`FWSEC-FRTS → Radix3 → GSP_INIT_DONE`) → **M2** выделение RM, установка
  GMMU v2, открытие канала (`0xC7C0` compute / `0xC7B5` копирование), тест дыма SM86.

### Сборка (только Ampere/Ada)
```bash
cd 00-engine
make TARGET=nvidia-ga10x bin/asm-llm-gpu  # 3090 / 4090
```

---

## DragonNova путь SM120 PTX (`00-engine/spike-sm120/`)

**Новое в этом форке.** Чистая реализация PTX для Blackwell (RTX 5060 Ti reported; other GPUs require testing).
Ручно написанные ядра на ассемблере PTX, скомпилированные с помощью `ptxas-blackwell -arch=sm_120`,
запущены через libcuda (без nvcc, без CUDA runtime, без NVRM ioctl — только libcuda для
контекста и памяти).

### Покрытие ядер (11 / 11 ПРОЙДЕНЫ)

| Ядро | Назначение | Файл | Проверено | Соответствие CPU ref |
|---|---|---|---|---|
| `smoke` | 256-поточная базовая векторная сумма | `smoke.ptx:1` | ✅ | точное |
| `q8block` | Q8_0 декванн + этап умножения 1 | `q8block.ptx:1` | ✅ | 1.1e-5 |
| `rmsnorm` | Layer norm | `layers.ptx:rmsnorm` | ✅ | 5.0e-7 |
| `argmax` | Token argmax (жадная выборка) | `layers.ptx:argmax` | ✅ | 5.0e-7 |
| `rope` | Ротационные позиционные встраивания | `mlp.ptx:rope` | ✅ | 2.7e-7 |
| `swiglu` | MLP gate активация | `mlp.ptx:swiglu` | ✅ | 3.0e-4 |
| `softmax` | Attention softmax | `attn.ptx:softmax` | ✅ | 8.4e-7 |
| `gqa` | Grouped-query attention (8 KV / 16 Q) | `attn.ptx:gqa` | ✅ | 7.8e-5 |
| `f32mat` | FP32 эталонное умножение матриц | `f32mat.ptx:1` | ✅ | 3.5e-6 |
| `vadd` | Векторная сумма (остаток) | `vadd.ptx:1` | ✅ | точное |
| `matmul_q8` | Полное Q8_0 умножение матриц (tiled) | `matmul_q8.ptx:1` | ✅ | rel < 1e-5 |

### Полный конвейер

- **Полный 28-слойный forward** (`full_forward_host.c`): Загружает веса Qwen3-0.6B в VRAM,
  запускает все 28 слоев трансформера через PTX ядра.
  Результат: **косинусное сходство 1.0** с CPU reference (точная forward pass).

- **Мультитокен + KV кэш** (`multi_forward_host.c`): 1 заполнение + 16 декодирование токенов,
  постраничный KV кэш (32 токена/блок), RoPE для каждой позиции, причинная маска.
  Результат: Соответствует эталонному поколению движка (одинаковая последовательность токенов).

- **Автоэргодическое поколение** (`gpu_generate_host.c`): Жадной выборки цикл
  (только декодирование, один токен за итерацию, добавление в KV кэш).
  Результат: **Точное совпадение** с жадным выходом движка (одинаковые ID токенов, одинаковое семя логитов).

- **Текст-вход / текст-выход чат** (`gpu_chat.py` / `./gpu-chat`): Сквозной интерфейс чата.
  Производительность: ~6.7 токен/сек (привязано к памяти; слитые ядра в ожидании оптимизации).

### Сборка и тестирование
```bash
cd 00-engine/spike-sm120

# Тестировать все 11 ядер + forward + поколение
./run-all.sh

# Интерактивный чат
./gpu-chat "Столица Франции"
```

---

## Выбор пути (Ampere/Ada vs Blackwell)

### Если у вас есть **RTX 3090 или 4090** (Ampere/Ada):
```bash
make TARGET=nvidia-ga10x bin/asm-llm-gpu
```

### Если у вас есть **RTX 5060 Ti, 5090 или другой Blackwell**:
```bash
cd 00-engine/spike-sm120
./run-all.sh                # Протестируйте все ядра
./gpu-chat "Привет"         # Интерактивный чат
```

---

## Производительность и оптимизация

### Текущее состояние (SM120 PTX)
- **Пиковая пропускная способность:** 6.7 токен/сек
- **Узким местом:** Привязано к памяти (196 запусков ядра/токен)
- **Оптимизация:** Слитые/пакетные ядра matmul требуют работы

### Планируемые улучшения
1. **Слитые ядра matmul** (Q8_0 × FP32 в одном ядре)
2. **Пакетные запросы** (несколько запросов одновременно)
3. **Оптимизация памяти** (лучшее расположение KV кэша)
4. **Мультиглавое внимание** (оптимизированные GQA ядра)

---

## Решение проблем GPU

### Проблема: `nvidia-smi` не найден
```bash
# Установите NVIDIA драйвер:
sudo apt install nvidia-driver-595
sudo apt install nvidia-cuda-toolkit
nvidia-smi  # Проверьте
```

### Проблема: PTX ядра не компилируются
```bash
# Убедитесь, что ptxas установлен:
which ptxas
# Если нет, установите CUDA Toolkit:
sudo apt install nvidia-cuda-toolkit
```

### Проблема: `libcuda.so` не найден
```bash
# Проверьте установку NVIDIA:
ldconfig -p | grep libcuda
# Добавьте переменную окружения:
export LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu:$LD_LIBRARY_PATH
```

### Проблема: Ошибка CUDA при запуске
```bash
# Проверьте версию драйвера:
nvidia-smi | grep Driver
# Версия CUDA должна совпадать с драйвером
```

---

## Дополнительные ресурсы

- **[README.ru.md](../README.ru.md)** — Русский README
- **[INSTALL.ru.md](INSTALL.ru.md)** — Руководство по установке
- **[ARCHITECTURE.ru.md](ARCHITECTURE.ru.md)** — Архитектура системы
- **[CONTRIBUTING.ru.md](CONTRIBUTING.ru.md)** — Рекомендации по вкладам

## Поддержка

Если у вас есть вопросы о GPU:
1. Смотрите раздел выше "Решение проблем GPU"
2. Откройте проблему (Issue) на [GitHub](https://github.com/HenricHuntsman/DragonNova-LLM/issues)
3. Смотрите исходный [00-engine/PORTING_SM120.md](../../00-engine/PORTING_SM120.md) для деталей портирования

Спасибо за интерес к GPU вычислениям! 🚀


## Upstream SM120 research baseline / Базовая версия SM120

[PR #132 porting notes](https://github.com/alesha-pro/llm.asm/blob/ac8685a0aa4b676d90ecd4ad006153501ab0cf0c/00-engine/PORTING_SM120.md) — pin `ac8685a0aa4b676d90ecd4ad006153501ab0cf0c` in a separate upstream checkout; build `make TARGET=nvidia-gb20x bin/asm-llm-gpu` from `00-engine`. RTX 5090 results are upstream-reported, not DragonNova RTX 5060 Ti measurements. Use Qwen3-0.6B-Q8_0.gguf and the documented llama.cpp verification procedure. Preserve the PTX path.
