#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
g++ -std=c++17 -Wall -Wextra -O2 replay.cpp -o replay
python3 -m unittest -v test_simulator
python3 simulator.py --local
python3 simulator.py --source "${1:-../data/normal.zip}" --session 2 --local
