#!/bin/bash
# tests/test_config.sh — comprehensive test suite for dragonnova config system
# Tests config.mk parsing, environment variable overrides, and CLI integration.
# 
# Exit codes: 0 = all pass, 1 = test failures, 2 = setup error

set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TEST_CONFIG_DIR="$ROOT/.test_config"
TEST_HOME="$ROOT/.test_home"

PASS=0
FAIL=0
SKIP=0

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

setup() {
    mkdir -p "$TEST_CONFIG_DIR" "$TEST_HOME/.config/dragonnova"
}

teardown() {
    rm -rf "$TEST_CONFIG_DIR" "$TEST_HOME" "$ROOT"/.test*.py
}

pass() {
    echo -e "${GREEN}✓${NC} $1"
    ((PASS++))
}

fail() {
    echo -e "${RED}✗${NC} $1"
    ((FAIL++))
}

skip() {
    echo -e "${YELLOW}⊘${NC} $1"
    ((SKIP++))
}

# ===========================================================================
# TEST SUITE
# ===========================================================================

echo "════════════════════════════════════════════════════════════════"
echo "  DragonNova Config System Verification"
echo "════════════════════════════════════════════════════════════════"

setup

# Test 1: Verify config.mk file exists and contains all variables
echo ""
echo "TEST 1: config.mk file structure"
if [[ -f "$ROOT/dragonnova/config.mk" ]]; then
    pass "config.mk file exists"
else
    fail "config.mk file not found"
    teardown
    exit 1
fi

# Check for required variables
for var in MODEL_DIR MODEL THREADS CTX PROMPT NTOK RAM SMP; do
    if grep -q "^${var}" "$ROOT/dragonnova/config.mk"; then
        pass "Variable $var defined"
    else
        fail "Variable $var missing"
    fi
done

# Test 2: Validate config.mk default values are set
echo ""
echo "TEST 2: config.mk default values"
MODEL_DIR=$(grep "^MODEL_DIR" "$ROOT/dragonnova/config.mk" | cut -d'=' -f2 | tr -d ' ')
MODEL=$(grep "^MODEL" "$ROOT/dragonnova/config.mk" | head -1 | cut -d'=' -f2 | tr -d ' ')
THREADS=$(grep "^THREADS" "$ROOT/dragonnova/config.mk" | cut -d'=' -f2 | tr -d ' ')
CTX=$(grep "^CTX" "$ROOT/dragonnova/config.mk" | cut -d'=' -f2 | tr -d ' ')
PROMPT=$(grep "^PROMPT" "$ROOT/dragonnova/config.mk" | cut -d'=' -f2 | tr -d ' ')
NTOK=$(grep "^NTOK" "$ROOT/dragonnova/config.mk" | cut -d'=' -f2 | tr -d ' ')
RAM=$(grep "^RAM" "$ROOT/dragonnova/config.mk" | cut -d'=' -f2 | tr -d ' ')
SMP=$(grep "^SMP" "$ROOT/dragonnova/config.mk" | cut -d'=' -f2 | tr -d ' ')

[[ -n "$MODEL_DIR" ]] && pass "MODEL_DIR default: $MODEL_DIR" || fail "MODEL_DIR not set"
[[ -n "$MODEL" ]] && pass "MODEL default: $MODEL" || fail "MODEL not set"
[[ -n "$THREADS" ]] && pass "THREADS default: $THREADS" || fail "THREADS not set"
[[ -n "$CTX" ]] && pass "CTX default: $CTX" || fail "CTX not set"
[[ -n "$PROMPT" ]] && pass "PROMPT default set" || fail "PROMPT not set"
[[ -n "$NTOK" ]] && pass "NTOK default: $NTOK" || fail "NTOK not set"
[[ -n "$RAM" ]] && pass "RAM default: $RAM" || fail "RAM not set"
[[ -n "$SMP" ]] && pass "SMP default: $SMP" || fail "SMP not set"

# Test 3: CLI environment variable detection
echo ""
echo "TEST 3: CLI environment variable detection"
if [[ -f "$ROOT/dragonnova/cli.py" ]]; then
    pass "cli.py file exists"
else
    fail "cli.py not found"
    teardown
    exit 1
fi

for var in DRAGONNOVA_ENGINE DRAGONNOVA_DATA DRAGONNOVA_MODEL DRAGONNOVA_THREADS DRAGONNOVA_CTX DRAGONNOVA_TEMP DRAGONNOVA_TOPP DRAGONNOVA_SEED; do
    if grep -q "$var" "$ROOT/dragonnova/cli.py"; then
        pass "Environment variable $var referenced"
    else
        fail "Environment variable $var not found"
    fi
done

# Test 4: load_config function exists and handles config file
echo ""
echo "TEST 4: Config file loading and parsing"
if grep -q "def load_config" "$ROOT/dragonnova/cli.py"; then
    pass "load_config function defined"
else
    fail "load_config function not found"
fi

if grep -q 'Path.home().*".config".*"dragonnova"' "$ROOT/dragonnova/cli.py"; then
    pass "Config location is ~/.config/dragonnova"
else
    fail "Config location not correctly specified"
fi

# Test 5: Environment variable precedence
echo ""
echo "TEST 5: Config precedence (env > file > defaults)"
if grep -q 'os.environ.get("DRAGONNOVA_' "$ROOT/dragonnova/cli.py"; then
    if grep -q 'if k in cfg and not os.environ.get("DRAGONNOVA_"' "$ROOT/dragonnova/cli.py"; then
        pass "Environment variables checked before config file"
    else
        fail "Environment variable precedence not verified"
    fi
else
    fail "Environment variable precedence not verified"
fi

# Test 6: CLI commands integrated with config
echo ""
echo "TEST 6: CLI command integration"
for cmd in run chat bench doctor models version; do
    if grep -q "def cmd_$cmd" "$ROOT/dragonnova/cli.py"; then
        pass "Command 'dragonnova $cmd' implemented"
    else
        fail "Command 'dragonnova $cmd' not found"
    fi
done

# Test 7: Config values used in run_engine
echo ""
echo "TEST 7: Config values used in engine execution"
if grep -q "cfg = load_config()" "$ROOT/dragonnova/cli.py"; then
    pass "load_config called in engine execution"
else
    fail "load_config not called in engine execution"
fi

# Test 8: Defaults for all required config keys
echo ""
echo "TEST 8: Default configuration values"
if grep -q '"threads"' "$ROOT/dragonnova/cli.py"; then
    pass "threads config key defined"
else
    fail "threads config key missing"
fi

if grep -q '"ctx"' "$ROOT/dragonnova/cli.py"; then
    pass "ctx config key defined"
else
    fail "ctx config key missing"
fi

if grep -q '"temp"' "$ROOT/dragonnova/cli.py"; then
    pass "temp config key defined"
else
    fail "temp config key missing"
fi

if grep -q '"topp"' "$ROOT/dragonnova/cli.py"; then
    pass "topp config key defined"
else
    fail "topp config key missing"
fi

if grep -q '"seed"' "$ROOT/dragonnova/cli.py"; then
    pass "seed config key defined"
else
    fail "seed config key missing"
fi

# Test 9: Thread configuration validation
echo ""
echo "TEST 9: Thread configuration"
if grep -q "THREADS" "$ROOT/dragonnova/config.mk"; then
    if [[ "$THREADS" =~ ^[0-9]+$ ]]; then
        pass "THREADS default is numeric: $THREADS"
    else
        fail "THREADS default not numeric: $THREADS"
    fi
else
    fail "THREADS not found"
fi

# Test 10: Context window configuration
echo ""
echo "TEST 10: Context window (CTX) configuration"
if [[ "$CTX" =~ ^[0-9]+$ ]]; then
    pass "CTX default is numeric: $CTX"
    if [[ "$CTX" -ge 1024 ]]; then
        pass "CTX default ($CTX) is reasonable"
    else
        fail "CTX default ($CTX) seems too small for LLM"
    fi
else
    fail "CTX not numeric: $CTX"
fi

# Test 11: Python config test - file parsing
echo ""
echo "TEST 11: Python config loading (file parsing)"
mkdir -p "$TEST_HOME/.config/dragonnova"
cat > "$TEST_HOME/.config/dragonnova/config" << 'EOF'
# Test config
threads = 8
ctx = 8192
temp = 0.7
topp = 0.90
seed = 123
EOF

cat > "$ROOT/.test_config_load.py" << 'PYTEST'
#!/usr/bin/env python3
import sys, os
from pathlib import Path

os.environ["HOME"] = sys.argv[1]
sys.path.insert(0, sys.argv[2])

try:
    from dragonnova.cli import load_config
    cfg = load_config()
    assert cfg['threads'] == '8', f"threads: expected 8, got {cfg['threads']}"
    assert cfg['ctx'] == '8192', f"ctx: expected 8192, got {cfg['ctx']}"
    assert cfg['temp'] == '0.7', f"temp: expected 0.7, got {cfg['temp']}"
    print("SUCCESS")
except Exception as e:
    print(f"ERROR: {e}", file=sys.stderr)
    sys.exit(1)
PYTEST

if python3 "$ROOT/.test_config_load.py" "$TEST_HOME" "$ROOT" 2>/dev/null | grep -q "SUCCESS"; then
    pass "Config file parsing works correctly"
else
    fail "Config file parsing failed"
fi

# Test 12: Python config test - env override
echo ""
echo "TEST 12: Python config - environment override"
cat > "$ROOT/.test_env_override.py" << 'PYTEST'
#!/usr/bin/env python3
import sys, os
from pathlib import Path

os.environ["HOME"] = sys.argv[1]
os.environ["DRAGONNOVA_THREADS"] = "12"
os.environ["DRAGONNOVA_CTX"] = "4096"
sys.path.insert(0, sys.argv[2])

try:
    from dragonnova.cli import load_config
    cfg = load_config()
    # Env vars should override file
    assert cfg['threads'] == '12', f"threads: env should override, got {cfg['threads']}"
    assert cfg['ctx'] == '4096', f"ctx: env should override, got {cfg['ctx']}"
    # File value should be used if no env var
    assert cfg['temp'] == '0.7', f"temp: file value should be used, got {cfg['temp']}"
    print("SUCCESS")
except Exception as e:
    print(f"ERROR: {e}", file=sys.stderr)
    sys.exit(1)
PYTEST

if python3 "$ROOT/.test_env_override.py" "$TEST_HOME" "$ROOT" 2>/dev/null | grep -q "SUCCESS"; then
    pass "Environment variable override works"
else
    fail "Environment variable override failed"
fi

# Test 13: Python config test - defaults
echo ""
echo "TEST 13: Python config - defaults when no config/env"
mkdir -p "$TEST_HOME/.config/dragonnova"
# Don't create config file

cat > "$ROOT/.test_defaults.py" << 'PYTEST'
#!/usr/bin/env python3
import sys, os
from pathlib import Path

os.environ["HOME"] = sys.argv[1]
# Clear all DRAGONNOVA_* vars
for key in list(os.environ.keys()):
    if key.startswith("DRAGONNOVA_"):
        del os.environ[key]

sys.path.insert(0, sys.argv[2])

try:
    from dragonnova.cli import load_config
    cfg = load_config()
    # Should have defaults
    assert 'threads' in cfg and cfg['threads'], "threads default missing"
    assert 'ctx' in cfg and cfg['ctx'], "ctx default missing"
    assert 'temp' in cfg, "temp default missing"
    assert 'topp' in cfg, "topp default missing"
    assert 'seed' in cfg, "seed default missing"
    print("SUCCESS")
except Exception as e:
    print(f"ERROR: {e}", file=sys.stderr)
    sys.exit(1)
PYTEST

if python3 "$ROOT/.test_defaults.py" "$TEST_HOME" "$ROOT" 2>/dev/null | grep -q "SUCCESS"; then
    pass "Default configuration fallback works"
else
    fail "Default fallback failed"
fi

# Test 14: Malformed config handling
echo ""
echo "TEST 14: Malformed config file handling"
cat > "$TEST_HOME/.config/dragonnova/config" << 'EOF'
# Valid line
threads = 8
# Invalid lines (should be ignored gracefully)
invalid_line_no_equals
key_with_no_value=
=value_with_no_key
some random text here
# More valid lines
ctx = 4096
EOF

cat > "$ROOT/.test_malformed.py" << 'PYTEST'
#!/usr/bin/env python3
import sys, os
from pathlib import Path

os.environ["HOME"] = sys.argv[1]
sys.path.insert(0, sys.argv[2])

try:
    from dragonnova.cli import load_config
    cfg = load_config()
    # Should still load valid lines
    assert cfg['threads'] == '8', f"Valid line not loaded: {cfg['threads']}"
    print("SUCCESS")
except Exception as e:
    print(f"ERROR: {e}", file=sys.stderr)
    sys.exit(1)
PYTEST

if python3 "$ROOT/.test_malformed.py" "$TEST_HOME" "$ROOT" 2>/dev/null | grep -q "SUCCESS"; then
    pass "Malformed config handled gracefully"
else
    fail "Malformed config not handled properly"
fi

# Test 15: CLI help documentation
echo ""
echo "TEST 15: CLI help and documentation"
if [[ -f "$ROOT/bin/dragonnova" ]]; then
    if "$ROOT/bin/dragonnova" --help 2>&1 | grep -q "dragonnova"; then
        pass "CLI help available"
    else
        fail "CLI help not working"
    fi
else
    skip "bin/dragonnova not found (may not be installed)"
fi

# Summary
echo ""
echo "════════════════════════════════════════════════════════════════"
echo -e "  ${GREEN}PASSED: $PASS${NC}"
echo -e "  ${RED}FAILED: $FAIL${NC}"
echo -e "  ${YELLOW}SKIPPED: $SKIP${NC}"
echo "════════════════════════════════════════════════════════════════"

teardown

exit $(( FAIL > 0 ? 1 : 0 ))
