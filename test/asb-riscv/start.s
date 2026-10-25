# start.s -- runs before main; the loader has already set pc, sp and hp
    .section .text.unlikely   # default ld puts this first in .text
    .globl _start
_start:
    .option push
    .option norelax
    la   gp, __global_pointer$      # gp for linker relaxation
    .option pop
    call main
1:  ebreak                          # halt: simulator stops on EBREAK