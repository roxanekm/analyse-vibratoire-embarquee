#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
rm -f build/diagnostic.tar.gz
ref=../../.local/references
python3 prepare.py "$ref/essai.bin"
cp "$ref"/{svm.bin,refs.hpp} build/
g++ -std=c++17 -O2 replay.cpp -o build/replay
g++ -std=c++17 -O2 -Ibuild supervise.cpp -o build/check
(cd build && ./check --check)
arm-linux-gnueabihf-g++ -std=c++17 -static -O2 -Ibuild supervise.cpp -o build/serveur61
file build/serveur61
H=../../.local/headers/usr/include
D=../../.local/headers/usr/lib/arm-linux-gnueabihf
L=../../.local/sysroot/lib
U=../../.local/sysroot/usr/lib
CXX=arm-linux-gnueabihf-g++
"$CXX" -std=c++17 -O2 -Wall -Wextra -fno-exceptions -fno-rtti \
 -isystem"$H"/{gtk-3.0,glib-2.0,cairo,pango-1.0,atk-1.0,gdk-pixbuf-2.0,harfbuzz,freetype2} \
 -I"$D/glib-2.0/include" -c main.cpp -o build/main.o
"$CXX" -nostdlib -no-pie -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 \
 -Wl,-rpath-link,"$L:$U" "$D/crt1.o" "$D/crti.o" build/main.o \
 "$U/libwayland-client.so.0" "$U/libgtk-3.so.0" "$U/libgdk-3.so.0" "$U/libgobject-2.0.so.0" "$U/libglib-2.0.so.0" "$U/libcairo.so.2" \
 "$L/libgcc_s.so.1" "$L/libc.so.6" "$D/libc_nonshared.a" "$L/ld-linux-armhf.so.3" -lgcc "$D/crtn.o" -o build/console61c
file build/console61c
arm-linux-gnueabihf-readelf -V build/console61c | grep 'Name: GLIBC'
tar -czf build/diagnostic.tar.gz run.sh endurance.sh -C build serveur61 console61c ref.bin svm.bin
ls -lh build/diagnostic.tar.gz
