#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p build
grep -Eq 'm_data.*0x10018000.*0x00028000' moteur_dsp.ld || { echo "Vérifier le script de liaison 96 / 160 Kio"; exit 1; }
python3 reference.py
arm-linux-gnueabihf-g++ -std=c++17 -O2 -static comparer.cpp -o build/comparer
make -j2
ls -lh build/{moteur_optimisation.elf,comparer,essai.bin}
