# Installing DragonNova-LLM tools (userspace, no root)

Everything installs to `~/.local` — no sudo required. Verified on Pop!_OS 26.04.

## 1. Toolchain (nasm)
```bash
# userspace nasm (no root):
cd /tmp && apt-get download nasm && dpkg-deb -x nasm_*.deb ~/.local/nasm-root
cp ~/.local/nasm-root/usr/bin/nasm ~/.local/bin/nasm
nasm -v    # NASM 3.01
```

## 2. DragonNova-LLM CLI (engine + model + man + completions)
```bash
cd ~/DragonNova-LLM
make install PREFIX=$HOME/.local
```
Installs:
- `~/.local/bin/dragonnova`                 (CLI entry)
- `~/.local/lib/dragonnova/asm-llm`         (static engine)
- `~/.local/lib/dragonnova/cli.py`
- `~/.local/share/dragonnova/models/qwen3-0.6b-q8_0.asmbin` (614 MB)
- `~/.local/share/man/man1/dragonnova.1`
- `~/.local/share/bash-completion/completions/dragonnova`
- `~/.local/share/zsh/site-functions/_dragonnova`

`~/.local/bin` is already on PATH in `~/.bashrc`/`~/.profile`.

## 3. zsh (userspace)
```bash
cd /tmp && apt-get download zsh zsh-common
for d in zsh*.deb; do dpkg-deb -x "$d" /tmp/zsh-root; done
cp /tmp/zsh-root/usr/bin/zsh ~/.local/bin/zsh
cp -r /tmp/zsh-root/usr/share/zsh/* ~/.local/share/zsh/
mkdir -p ~/.local/lib/zsh/5.9
cp -r /tmp/zsh-root/usr/lib/x86_64-linux-gnu/zsh/5.9/* ~/.local/lib/zsh/5.9/
```
`~/.zshrc` sets `module_path`, `FPATH`, and runs `compinit` so the
`dragonnova` completion works. Launch with `zsh`.

> Changing the login shell needs root (`chsh`); until then run `zsh` directly,
> or add `exec zsh` to the end of `~/.bashrc`.

## Verify
```bash
dragonnova doctor
dragonnova run --raw -p "The capital of France is" -n 16
dragonnova bench
zsh    # then: dragonnova <TAB>  -> run chat bench doctor models version
```

## Uninstall
```bash
make -C ~/DragonNova-LLM uninstall PREFIX=$HOME/.local
rm -f ~/.local/bin/nasm ~/.local/bin/zsh ~/.zshrc
rm -rf ~/.local/lib/zsh ~/.local/share/zsh ~/.local/nasm-root
```