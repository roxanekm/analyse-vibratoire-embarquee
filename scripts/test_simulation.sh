#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PYTHONDONTWRITEBYTECODE=1
unset PYTHONOPTIMIZE
python3 tests/performance/test_mesures.py
TEST_N=75 python3 tests/integration/test_pc.py
python3 tests/integration/test_non_regression.py
