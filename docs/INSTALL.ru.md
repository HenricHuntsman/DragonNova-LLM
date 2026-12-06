# Установка инструментов DragonNova-LLM (пользовательское пространство, без root)

Все устанавливается в `~/.local` — не требуется sudo. Проверено на Pop!_OS 26.04.

## 1. Инструментарий (nasm)
```bash
# nasm пользовательского пространства (без root):
cd /tmp && apt-get download nasm && dpkg-deb -x nasm_*.deb ~/.local/nasm-root
cp ~/.local/nasm-root/usr/bin/nasm ~/.local/bin/nasm
nasm -v    # NASM 3.01
```

## 2. CLI DragonNova-LLM (движок + модель + справка + дополнения)
```bash
cd ~/DragonNova-LLM
make install PREFIX=$HOME/.local
```
Устанавливает:
- `~/.local/bin/dragonnova`                 (вход CLI)
- `~/.local/lib/dragonnova/asm-llm`         (статический движок)
- `~/.local/lib/dragonnova/cli.py`
- `~/.local/share/dragonnova/models/qwen3-0.6b-q8_0.asmbin` (614 MB)
- `~/.local/share/man/man1/dragonnova.1`
- `~/.local/share/bash-completion/completions/dragonnova`
- `~/.local/share/zsh/site-functions/_dragonnova`

`~/.local/bin` уже находится на PATH в `~/.bashrc`/`~/.profile`.

## 3. zsh (пользовательское пространство)
```bash
cd /tmp && apt-get download zsh zsh-common
for d in zsh*.deb; do dpkg-deb -x "$d" /tmp/zsh-root; done
cp /tmp/zsh-root/usr/bin/zsh ~/.local/bin/zsh
cp -r /tmp/zsh-root/usr/share/zsh/* ~/.local/share/zsh/
mkdir -p ~/.local/lib/zsh/5.9
cp -r /tmp/zsh-root/usr/lib/x86_64-linux-gnu/zsh/5.9/* ~/.local/lib/zsh/5.9/
```
`~/.zshrc` устанавливает `module_path`, `FPATH` и запускает `compinit`, чтобы
`dragonnova` дополнение работало. Запустите с `zsh`.

> Изменение оболочки входа требует root (`chsh`); до тех пор запустите `zsh` напрямую,
> или добавьте `exec zsh` в конец `~/.bashrc`.

## Проверка
```bash
dragonnova doctor
dragonnova run --raw -p "Столица Франции" -n 16
dragonnova bench
zsh    # затем: dragonnova <TAB>  -> run chat bench doctor models version
```

## Удаление
```bash
make -C ~/DragonNova-LLM uninstall PREFIX=$HOME/.local
rm -f ~/.local/bin/nasm ~/.local/bin/zsh ~/.zshrc
rm -rf ~/.local/lib/zsh ~/.local/share/zsh ~/.local/nasm-root
```

---

## Дополнительная конфигурация GPU (NVIDIA CUDA)

Если у вас есть NVIDIA GPU (например, RTX 5060 Ti), вы можете включить поддержку GPU:

### Установка NVIDIA драйвера
```bash
# Проверьте версию драйвера:
nvidia-smi

# Если не установлен:
sudo apt install nvidia-driver-595
sudo apt install nvidia-cuda-toolkit
```

### Включение GPU вывода
```bash
# Установить переменную окружения:
export DRAGONNOVA_GPU=1

# Или добавить в ~/.bashrc:
echo 'export DRAGONNOVA_GPU=1' >> ~/.bashrc
source ~/.bashrc

# Проверить:
dragonnova doctor | grep GPU
```

### Тестирование GPU
```bash
# Быстрый тест:
dragonnova run --gpu -p "Привет" -n 32

# Интерактивный чат:
dragonnova chat --gpu

# Бенчмарк:
dragonnova bench --gpu
```

---

## Решение проблем

### Проблема: `nasm: command not found`
**Решение:** Убедитесь, что `~/.local/bin` находится на PATH:
```bash
echo $PATH | grep ~/.local/bin
# Если нет, добавьте в ~/.bashrc:
export PATH="$HOME/.local/bin:$PATH"
source ~/.bashrc
```

### Проблема: `dragonnova: command not found`
**Решение:** Запустите `make install` снова:
```bash
cd ~/DragonNova-LLM
make install PREFIX=$HOME/.local
```

### Проблема: GPU не обнаружен
**Решение:** Проверьте установку NVIDIA:
```bash
nvidia-smi                  # Проверьте видеокарту
dragonnova doctor           # Проверьте конфигурацию
export DRAGONNOVA_GPU=1
dragonnova run --gpu -p "тест" -n 10
```

### Проблема: Ошибка при сборке `asm-llm`
**Решение:** Убедитесь, что установлены все зависимости:
```bash
dragonnova doctor
# Проверьте статус всех инструментов
```

---

## Дополнительные ресурсы

- **[README.ru.md](../README.ru.md)** — Русский README
- **[docs/gpu.ru.md](gpu.ru.md)** — Документация GPU
- **[docs/ARCHITECTURE.ru.md](ARCHITECTURE.ru.md)** — Архитектура системы
- **[CONTRIBUTING.md](../CONTRIBUTING.md)** — Рекомендации по вкладам

## Поддержка

Если у вас есть вопросы:
1. Смотрите [docs/gpu.ru.md](gpu.ru.md) для проблем GPU
2. Смотрите [docs/CONTRIBUTING.ru.md](CONTRIBUTING.ru.md) для рекомендаций по вкладам
3. Откройте проблему (Issue) на [GitHub](https://github.com/HenricHuntsman/DragonNova-LLM/issues)

Спасибо за использование DragonNova! 🚀
