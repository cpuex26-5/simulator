#!/bin/sh
# cpptobin.sh NAME.cpp [OPT] -- build NAME.bin (flat image, code at address 0)
set -e
[ $# -ge 1 ] || { echo "usage: $0 NAME.cpp [-O0|-O1|-O2|-Os]" >&2; exit 1; }

# toolchain prefix: riscv64-elf- (Homebrew) or riscv64-unknown-elf- (riscv-gnu-toolchain, apt), whichever is in PATH
if command -v riscv64-elf-gcc >/dev/null 2>&1; then P=riscv64-elf-
elif command -v riscv64-unknown-elf-gcc >/dev/null 2>&1; then P=riscv64-unknown-elf-
else echo "$0: no RISC-V toolchain in PATH (riscv64-elf-gcc or riscv64-unknown-elf-gcc)" >&2; exit 1
fi

src=$1
opt=${2:--O2}
name=${src%.*}                       # fib.cpp -> fib
dir=$(dirname "$0")                  # start.s lives next to this script
elf="$name.elf"
trap 'rm -f "$elf"' EXIT             # delete the .elf on exit, even after an error

${P}g++ -march=rv32i -mabi=ilp32 "$opt" \
    -ffreestanding -fno-exceptions -fno-rtti -nostdlib \
    -Wl,-Ttext=0 -Wl,--no-warn-rwx-segments \
    "$dir/start.s" "$src" -o "$elf"
${P}objcopy -O binary "$elf" "$name.bin"

echo "$name.bin: $(wc -c < "$name.bin" | tr -d ' ') bytes, entry $(${P}readelf -h "$elf" | awk '/Entry/{print $4}')"

# Usage:
# ./cpptobin.sh fib.cpp          # -O2 default → fib.elf, fib.bin
# ./cpptobin.sh glob.cpp -O0     # pick optimisation level
# ./cpptobin.sh ../x/foo.cpp     # works on other folders; output lands beside foo.cpp