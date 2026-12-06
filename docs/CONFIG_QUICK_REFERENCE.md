# DragonNova Config System - Quick Reference

## Configuration Precedence (Highest → Lowest)

```
1. CLI Arguments      → dragonnova run -t 8 -c 2048
2. Environment Vars  → export DRAGONNOVA_THREADS=12
3. Config File       → ~/.config/dragonnova/config
4. Built-in Defaults → Hard-coded in cli.py
```

## Key Configuration Variables

| Variable | Env Var | CLI Flag | Default | Range |
|----------|---------|----------|---------|-------|
| threads | DRAGONNOVA_THREADS | -t | 4 | 1+ |
| ctx | DRAGONNOVA_CTX | -c | 2048 | 1024+ |
| temp | DRAGONNOVA_TEMP | --temp | 0.0 | 0.0-1.0 |
| topp | DRAGONNOVA_TOPP | --topp | 0.95 | 0.0-1.0 |
| seed | DRAGONNOVA_SEED | --seed | 42 | any |

## Config File Format

Location: `~/.config/dragonnova/config`

```bash
# Example config file
threads = 8
ctx = 4096
temp = 0.7
topp = 0.90
seed = 123
```

## Common Usage Patterns

### Pattern 1: Use Defaults
```bash
dragonnova run -p "What is AI?"
# Uses: threads=4, ctx=2048, temp=0.0 (from defaults)
```

### Pattern 2: Config File
```bash
# ~/.config/dragonnova/config
threads = 8
ctx = 8192

# Then:
dragonnova run -p "Explain ML"
# Uses: threads=8, ctx=8192 (from file), temp=0.0 (default)
```

### Pattern 3: Environment Override
```bash
export DRAGONNOVA_THREADS=16
export DRAGONNOVA_CTX=4096
dragonnova chat
# Uses: threads=16, ctx=4096 (from env), other values from file/default
```

### Pattern 4: CLI Override
```bash
dragonnova run -t 12 -c 2048 -p "prompt" --temp 0.8
# Uses: ALL values from CLI args
```

## Commands

| Command | Usage | Config Support |
|---------|-------|-----------------|
| run | `dragonnova run -p "prompt" -n 128` | ✅ Full |
| chat | `dragonnova chat` | ✅ Full |
| bench | `dragonnova bench` | ✅ Full |
| doctor | `dragonnova doctor` | ✅ Shows config |
| models | `dragonnova models` | ✅ Supported |
| version | `dragonnova version` | ✅ Supported |

## Verification

Run the test suite:
```bash
cd /workspaces/DragonNova-LLM
./tests/test_config.sh
```

Expected: 49 PASSED, 0 FAILED

## See Also

- **CONFIG.md** — Comprehensive configuration guide with examples
- **VERIFICATION_CONFIG.md** — Detailed verification report
- **dragonnova/cli.py** — Implementation source code
- **dragonnova/config.mk** — Build-time configuration
