#!/usr/bin/env bash
# Each phase is required. Preserve diagnostics and the first failing exit code.
set -euo pipefail
cd "$(dirname "$0")"
echo 'Checking host launch limits'
./test/run-negative-tests.sh
echo 'Checking numerical edge cases on SM120'
./test/run-edge-cases.sh
echo 'Running kernel checks, forward passes and generation'
./run-all.sh
echo 'Extended SM120 suite completed'
