## How to use
`make`, then run the following at `sim/`:
```
./sim [OPTIONS] prog.bin
./sim [--timing] [--debug] [--log[=FILE]] prog.bin
./sim [-t] [-d] [-l] prog.bin
```
| option | |
| :-- | :-- |
| -t, --timing      | count cycle timing |
| -d, --debug       | interactive debug mode |
| -l, --log[=FILE]  | write trace to FILE, default to trace.log |
| -h, --help        | show this help and exit |

**Reminder:** `--log FILE` does not work here.

### RISC-V Assembler

Usage:
```
./test/asb-riscv/asmtobin.sh loop.s           # → loop.bin (.S also works, runs the C preprocessor)
./test/asb-riscv/asmtobin.sh ../x/foo.s       # works on other folders; output lands beside foo.s
```

### Output location
| source | output to |
| :-- | :-- |
| program output    | cout |
| debug             | cerr |
| log               | trace.log or optional specified path |

### Debug features
| command | do |
| :-- | :-- |
| enter                     | execute and print next pc & instruction |
| `c`                       | continue, no step |
| `until pc <addr>`         | run until just before specified pc, cleared when hit |
| `until mem <addr> <val>`  | run until word dmem[addr] == val, cleared when hit |
| `watch <addr>`            | stop just before a **store** touches addr, not cleared when hit, one address at a time |
| `awatch <addr>`           | stop just before a **load or store** touches addr, not cleared when hit, one address at a time |
| `r`                       | dump all 32 reg[], 4 per row |
| `f`                       | dump all 32 freg[], bit + float value, 2 per row |
| `h`                       | help docs |
| `q`, Ctrl-D               | quit |

Note: Current `watch` and `awatch` do not stop at the current instruction.

```
4:      addi x3, x3, -872
(sim)                       // <- here the above instruction is not yet executed. enter to execute pc=4, then print instruction pc=8
```

### Register names
Followed the RISC-V register naming:
```
static const char *xname[32] = {
    "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
    "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
    "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
    "s8",   "s9", "s10","s11","t3", "t4", "t5", "t6",
};
```
```
static const char *fname[32] = {
    "ft0", "ft1", "ft2",  "ft3",  "ft4", "ft5", "ft6",  "ft7",
    "fs0", "fs1", "fa0",  "fa1",  "fa2", "fa3", "fa4",  "fa5",
    "fa6", "fa7", "fs2",  "fs3",  "fs4", "fs5", "fs6",  "fs7",
    "fs8", "fs9", "fs10", "fs11", "ft8", "ft9", "ft10", "ft11",
};
```