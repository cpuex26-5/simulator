#!/bin/sh
# asmtobin.sh NAME.s -- build NAME.bin (flat image, code at address 0)
# No start.s: the source is the whole program; first instruction runs at 0.
set -e
[ $# -ge 1 ] || { echo "usage: $0 NAME.s|NAME.S" >&2; exit 1; }

src=$1
name=${src%.*}                       # loop.s -> loop
elf="$name.elf"
trap 'rm -f "$elf"' EXIT             # delete the .elf on exit, even after an error

riscv64-elf-gcc -march=rv32if -mabi=ilp32 -nostdlib \
    -Wl,-Ttext=0 -Wl,--no-warn-rwx-segments \
    "$src" -o "$elf"
riscv64-elf-objcopy -O binary "$elf" "$name.bin"

echo "$name.bin: $(wc -c < "$name.bin" | tr -d ' ') bytes, entry $(riscv64-elf-readelf -h "$elf" | awk '/Entry/{print $4}')"

# Usage:
# ./asmtobin.sh loop.s           # → loop.bin (.S also works, runs the C preprocessor)
# ./asmtobin.sh ../x/foo.s       # works on other folders; output lands beside foo.s
