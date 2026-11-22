#!/bin/sh
# asmtobin.sh NAME.s -- build NAME.bin (flat image, code at address 0)
# No start.s: the source is the whole program; first instruction runs at 0.
set -e
[ $# -ge 1 ] || { echo "usage: $0 NAME.s|NAME.S" >&2; exit 1; }

# toolchain prefix: riscv64-elf- (Homebrew) or riscv64-unknown-elf- (riscv-gnu-toolchain, apt), whichever is in PATH
if command -v riscv64-elf-gcc >/dev/null 2>&1; then P=riscv64-elf-
elif command -v riscv64-unknown-elf-gcc >/dev/null 2>&1; then P=riscv64-unknown-elf-
else echo "$0: no RISC-V toolchain in PATH (riscv64-elf-gcc or riscv64-unknown-elf-gcc)" >&2; exit 1
fi

src=$1
name=${src%.*}                       # loop.s -> loop
elf="$name.elf"
trap 'rm -f "$elf"' EXIT             # delete the .elf on exit, even after an error

${P}gcc -march=rv32if -mabi=ilp32 -nostdlib \
    -Wl,-Ttext=0 -Wl,--no-warn-rwx-segments \
    "$src" -o "$elf"
${P}objcopy -O binary "$elf" "$name.bin"

echo "$name.bin: $(wc -c < "$name.bin" | tr -d ' ') bytes, entry $(${P}readelf -h "$elf" | awk '/Entry/{print $4}')"

# Usage:
# ./asmtobin.sh loop.s           # → loop.bin (.S also works, runs the C preprocessor)
# ./asmtobin.sh ../x/foo.s       # works on other folders; output lands beside foo.s
