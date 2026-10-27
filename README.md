**Contents**
- [How to use](#how-to-use)
  - [RISC-V Assembler](#risc-v-assembler)
  - [Output location](#output-location)
  - [Debug features](#debug-features)
  - [Register names](#register-names)
- [Timing Model](#timing-model)
  - [Basic conditions](#basic-conditions)
  - [Ready-separated case (only with forwarding)](#ready-separated-case-only-with-forwarding)
  - [Latency each stage](#latency-each-stage)
  - [Written reg is ready when:](#written-reg-is-ready-when)
  - [Branch prediction / Next instruction cycle starts at:](#branch-prediction--next-instruction-cycle-starts-at)
  - [Forwarding Handled](#forwarding-handled) requirements for hardware (?)
  - [Config](#config)


## assembly (.s) -> .bin

Run the following at `sim/`:
```
./test/asb-riscv/asmtobin.sh loop.s           # → loop.bin (.S also works, runs the C preprocessor)
./test/asb-riscv/asmtobin.sh ../x/foo.s       # works on other folders; output lands beside foo.s
```

## Simulator - Usage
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

**Reminder:** `--log FILE` does not work here. Use `--log=FILE` or `-lFILE`.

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
(sim) 
```
Here, the above instruction (`pc=4`) was not yet executed. Enter to execute `pc=4`, then print instruction `pc=8`.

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


## Timing Model

### Basic conditions
```
b[s] = max(e[s-1], pb[s+1]);            // previous instruction must leave that stage already
b[EX] = max(e[ID], pb[MEM], ready);     // all operands must be ready (except store)
e[s] = b[s] + lat;
```

### Ready-separated case (only with forwarding)
```
store instr:    EX needs rs1,   MEM needs rs2       <= load->store with same reg data (rs2) can forward MEM->MEM
b[EX] = max(e[ID], pb[MEM], ready[rs1])
b[MEM] = max(e[EX], pb[WB], ready[rs2])
```

### Latency each stage
| Stage | Latency |
| :-- | :-- |
| IF | `lat_IF` |
| ID | `lat_ID` |
| EX | int: `lat_alu` / fpu `lat_fadd`, `lat_fmul`, etc. |
| MEM | load/store `lat_mem + miss_penalty`, else `1` |
| WB | `lat_WB` |

### Written reg is ready when:
| case | ready |
| :-- | :-- |
| load                  | `e[MEM]` |
| non-load              | `e[EX]` |
| if no forwarding, all | `e[WB]` |

### Branch prediction / Next instruction cycle starts at:
- conditional branch
    - miss:             `e[EX]`
    - correct taken:    `e[ID]`
    - correct untaken:  `b[IF] + 1`
- JAL:  `e[ID]`
- JALR: `e[EX]`
- else: `b[IF] + 1`

Note: In case that 'taken' is predicted, normally it will have to resolve destination in ID and costs 1 cycle stall,
unless we add BTB (branch target buffer), a table in IF that maps a pc to its last target (calculated last time).

### Forwarding Handled
| #     | Path (hardware)                               | Producer → Consumer       | Bubbles   | Examples |
| :-- | :-- | :-- | :-- | :-- |
| 1     | EX→EX (EX/MEM register → EX input)            | EX result → input EX          | 0         | `add x5`→`add.. x5` |
| 2     | MEM→EX (MEM/WB register → EX input)           | load → EX                     | 1         | `lw x5`→`add.. x5` |
| 2b    | MEM→EX, non-load                              | EX/load → EX (2 instr later)  | 0         | same with 1. and 2. with one unrelated instruction between |
| 3     | MEM→MEM (MEM/WB register → store-data input)  | load → store data             | 0         | `lw x5`→`sw x5` `flw f1`→`fsw f1` |
| 3b    | EX→MEM                                        | EX result → store data        | 0         | `add x5`→`sw x5` |
| 4     | WB→ID (reg written in the first half of the cycle, read in the second) | any → read in ID | 2 (no forwarding) | `ready = e[WB]`; the consumer's EX starts at `e[WB]` |

Note for row 4: (even when no forwarding, the model does this forwarding)
```
cycle    0   1   2   3   4   5   6
add x5   IF  ID  EX  MEM WB
add ..x5     IF  ID  --  --  EX  MEM     ready[x5] = e[WB] = 5
```
This is for model behaviour description. **Real hardware build can focus only 1~3.**

### Config
`config/timing.cfg` (missing keys keep defaults in `config.hpp`)
| key | val |
| :-- | :-- |
| `lat_IF`       | 1 |
| `lat_ID`       | 1 |
| `lat_alu`      | 1 |
| `lat_mem`      | 1 |
| `lat_WB`       | 1 |
| `lat_fadd`     | 2 |
| `lat_fmul`     | 3 |
| `lat_fdiv`     | 10 |
| `lat_fsqrt`    | 10 |
| `lat_fcmp`     | 1 |
| `lat_fcvt`     | 2 |
| `lat_fmv`      | 1 |
| `miss_penalty` | 20 |
| `forward`      | 1 |
