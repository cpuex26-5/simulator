# start.s -- runs before main; the loader sets only pc, all registers start at 0, same as core
    .section .text.unlikely   # default ld puts this first in .text
    .globl _start
_start:
    .option push
    .option norelax
    la   gp, __global_pointer$      # gp for linker relaxation
    .option pop
    li   sp, 0x08000000             # stack top = end of DMEM (128 MiB), same as hamal
    call main
1:  ebreak                          # halt: simulator stops on EBREAK