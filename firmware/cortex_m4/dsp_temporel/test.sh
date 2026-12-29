#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p build
gcc -std=gnu11 -Os -Wall -Wextra -Werror -fPIC -shared temporel.c -lm -o build/temporel.so
python3 verifier.py
arm-none-eabi-gcc -std=gnu11 -Os -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Wall -Wextra -Werror -fstack-usage -c temporel.c -o build/temporel.o
arm-none-eabi-size build/temporel.o
cat build/temporel.su
