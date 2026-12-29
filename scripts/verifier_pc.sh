#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PYTHONDONTWRITEBYTECODE=1
unset PYTHONOPTIMIZE
app=application/cortex_a7
(
 cd "$app"
 mkdir -p build
 python3 prepare.py ../../.local/references/essai.bin
 cp ../../.local/references/{refs.hpp,svm.bin} build/
 g++ -std=c++17 -O2 replay.cpp -o build/replay
 g++ -std=c++17 -O2 -Ibuild supervise.cpp -o build/check
 (cd build && ./check --check)
)
bash scripts/test_simulation.sh
python3 tests/couverture/verifier.py
python3 tests/performance/verifier_wp.py .local/mesures/session-3T4JN0
echo "Contrôles PC terminés"
