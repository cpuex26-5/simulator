**Contents**
- [How to use](#how-to-use)
  - [Output location](#output-location)
  - [MMIO](#mmio)
  - [Debug features](#debug-features)
  - [Debug TUI](#debug-tui)
  - [Register names](#register-names)
- [Timing Model](#timing-model)
  - [Basic conditions](#basic-conditions)
  - [Ready-separated case (only with forwarding)](#ready-separated-case-only-with-forwarding)
  - [Latency each stage](#latency-each-stage)
  - [Written reg is ready when:](#written-reg-is-ready-when)
  - [Branch prediction / Next instruction cycle starts at:](#branch-prediction--next-instruction-cycle-starts-at)
  - [Forwarding Handled](#forwarding-handled) requirements for hardware (?)
  - [Config](#config)


## How to use
`make`, then run the following at `sim/`:
```
./sim [OPTIONS] prog.bin
./sim [--timing[=nosort]] [--debug] [--log[=FILE]] prog.bin
./sim [-t] [-d] [-l] prog.bin
```
| option | |
| :-- | :-- |
| -t, --timing[=SUB] | count cycle timing; SUB `sort` / `nosort` = per-instr count order (overrides `stat_sort`), e.g. `-t=nosort` |
| -d, --debug       | interactive debug mode |
| --config FILE     | read the `timing.cfg` and `opt.cfg` keys from FILE (see Config) |
| -l, --log[=FILE]  | write trace to FILE, default to trace.log |
| -i, --input FILE  | UART input (RX) from FILE, default: no input; `.sld`/`.txt` converted like `server.py` (see Output location) |
| -o, --output FILE | UART output (TX) to FILE, default: stdout (`-d`: prog.out) |
| -n, --max-instr N | stop after N instructions, default: no limit |
| -j, --json[=FILE] | also write the Stat Report to FILE as JSON (timing keys need `-t`), default: `<program>.json` in the current dir; see Stat Report JSON |
| -h, --help        | show this help and exit |

**Exit status:** 0 = normal halt (ecall / ebreak / debugger quit), 1 = usage or setup error (bad option, file not found), 2 = runtime fault (error message + backtrace; use `-d` to inspect the halt in the TUI) or board-fail warning (RX FIFO overrun with `-t`, program larger than the board IMEM).

**Memory:** `prog.bin` is loaded into IMEM at 0 only, like the board's boot loader; the board IMEM is 64 KiB (16Ki instructions), the sim IMEM 256 KiB, so a program past 64 KiB prints `warning: program is N bytes, board IMEM is 65536 bytes` and still runs (exit status 2), and one past 256 KiB is a setup error; DMEM starts unwritten (all 0 in sim, not initialized on board). A load of a byte no store has written prints `warning: load before any store` and the run goes on (exit status unchanged).

**Reminder:** `--log FILE` and `--json FILE` do not work here (optional argument). Use `--log=FILE` / `-lFILE`, `--json=FILE` / `-jFILE`.

### Output location
| source | input | output |
| :-- | :-- | :-- |
| UART              | `-i FILE` (none if omitted) | `-o FILE` or stdout; with `-d`: `prog.out` in the current dir |
| 7seg              | -     | cerr (output when written) |
| debug             | cin   | cerr |
| log               | -     | optional specified path or trace.log  |
| stat report       | -     | cerr |

The `0xaa` that tells server.py to send the input comes from the boot loader, as on the board (fpu-memory `docs/uart_protcol.md`), so the program reads input from its first instruction and sends no `0xaa`. A `0xaa` the program does send is ordinary output and lands in the `-o` file, as server.py would save it. With `-i -t` the loader's `0xaa` is on the TX wire for the first `uart_byte_cycles`, and input byte n arrives at that + `server_delay` + n x `uart_byte_cycles`.
UART input is never stdin: stdin carries debugger commands (`-d`). Without `-i`, RX_VALID stays 0, and a program that keeps polling for input halts with a message. Reading UART_RX_DATA with no input left halts with the same message (the board would wait forever).
UART files are opened in binary mode, so a PPM written via TX is byte-exact. stdout carries only the program's UART output:
```
./sim -i contest.sld -o output.ppm prog.bin
./sim prog.bin > output.ppm
```
The `-i` file is converted by extension the same way `server.py -d` sends it (`cpuex-v1.6/server/reader.py` `data_reader`, little-endian):

| extension | RX bytes |
| :-- | :-- |
| `.sld` | each word of the SLD grammar as a 4-byte int32 / float32 (n_lights is a float, as in reader.py) |
| `.txt` | each word as a 4-byte float32 |
| other  | file bytes as they are (e.g. an already converted `contest.bin`) |

### MMIO
| address | name | access | sim |
| :-- | :-- | :-- | :-- |
| `0xffff_0000` | UART_TX_DATA  | write [7:0]  | byte to `-o` file / stdout |
| `0xffff_0004` | UART_RX_DATA  | read [7:0]   | next byte of the `-i` input (after conversion) |
| `0xffff_0008` | UART_STATUS   | read [3:0]   | bit0 RX_VALID, bit1 TX_READY (always 1), bit2 RX_ERROR / bit3 RX_OVERRUN (always 0) |
| `0xffff_0010` | SEVENSEG_DATA | write [31:0] | printed to cerr |

Same map as team `fpu-memory/mmio/mmio_controller.sv`. Any other `0xffff_xxxx` access, or the wrong direction, halts with `MMIO: invalid load/store` (the actual board ignores it).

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
| `bt`                      | backtrace (call stack), innermost first |
| `h`, `help`               | help docs |
| `q`, `quit`               | quit |
| Ctrl-C                    | stop a run (`c` / `until` / `watch`) at the next instruction; at the prompt, clear the typed text |
| Shift-→ / ←, `tui`, `cli` | switch to TUI / back to CLI |
| ↑ / ↓, Ctrl-P / N         | previous / next command (like a shell; empty lines and repeats not kept) |
| Ctrl-A / E, Home / End    | cursor to line start / end |
| ← / →, Ctrl-B / F         | cursor one char left / right |
| Alt-b / f, Alt-← / →      | cursor one word left / right |
| Backspace, Ctrl-H         | delete char left |
| Delete, Ctrl-D            | delete char under cursor (Ctrl-D never quits) |
| Ctrl-W U K, Alt-d         | cut word left / to line start / to line end / word right (Alt-Backspace: word left) |
| Ctrl-Y T L                | paste the last cut / swap two chars / clear the CLI screen (TUI: redraw) |
| Shift-↑ / ↓, wheel, click | TUI: move the marker through the last 1024 instructions |
| Tab, `isa`, `plain`       | TUI instruction view: isa (`addi x2, x2, -96`) / plain (`x2 = x2 + -96`) |

Alt on a Mac = Option: Option-← / →, Option-b / f / d (US / ABC layout) and Option-Backspace work without settings; on other layouts turn on "Use Option as Meta key" (Terminal) / Left Option = Esc+ (iTerm2) / `terminal.integrated.macOptionIsMeta` (VS Code).

Note: Current `watch` and `awatch` do not stop at the current instruction.

```
4:      addi x3, x3, -872
(sim) 
```
Here, the above instruction (`pc=4`) was not yet executed. Enter to execute `pc=4`, then print instruction `pc=8`.

### Debug TUI
`-d` has two pages: **CLI** (the `(sim)` prompt above) and **TUI** (Shift-→ or `tui` to open, Shift-← or `cli` to go back; each keeps its own text).
```
(sim) _
live                                         <- status: live / history -N / 1024 / halted
 instr_num: pc          instr                <- column header
       1: 0x00000000  auipc x3, 0x00002      zero 0x00000000  ra   0x00000000
>      2: 0x00000004  addi x3, x3, -1868     sp   0x00000000  gp   0x000018b4
       ...                                   ...   (x0..x31, then f0..f31, 2 per row)
       3: 0x00000008  jal x1, 0x00000080  (next)

enter                     | execute and print next pc & instruction     <- help text, same as `h`
...
```
- 32 rows = last executed instructions, `instr_num: pc instr`; row 33 (gray) = next instruction, what Enter runs.
- Register table = state right after the marked instruction; the register it wrote is yellow.
- Plain view also shows register values: x as signed decimal, except ra/sp/gp/tp in hex (pointers, as gdb does); f as float. A register has no sign itself; the instruction decides (`blt` vs `bltu`). isa view shows hex.
- Plain view: `x5 = mem[x2 + 12]`, `x5 < x6 ? 0x000001b8`, `x1 = pc + 4, goto 0x00000190`, `x5 = 100` (li), `nop`; `<u` = unsigned, `>>` logical / `>>>` arithmetic, `(i8)`/`(u8)` = byte load sign/zero-extended.
- Shift-↑ / ↓ only view the past, the sim never goes back. Enter, `c`, `until`, ... run as usual, then the marker lands on the newest instruction.
- Commands typed on the TUI run on the CLI, so their output (`h`, `r`, 7seg, errors) is there.
- Call stack column = backtrace at the marked instruction, follows Shift-↑ / ↓. `#0 <pc> in <func>`: #0 = current instruction, #1.. = each caller's `jal`, `func` = function start address.
- History = 1024 instructions (`HIST` in `debug.hpp`). Not a terminal (e.g. `printf 'c\n' | ./sim -d prog.bin`): plain CLI only.
- Full TUI = ~51 lines x 136 columns. Shorter terminal: help lines are cut from the bottom and the last row says how many are hidden (`h` prints all on the CLI, or zoom out with Cmd -); narrower: lines are cut at the right edge. Stuck terminal after a crash: `reset`.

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
b[IF] = max(cycle, pb[ID] + 1 - lat_IF);    // IF1 and IF2 hold one instruction each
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
| EX | int: `lat_alu`; FPU op with a float result: `1`, the FPU finishes it beside later instructions (one FPU op at a time); `fcvt.w.s`: `lat_fcvt` + 1 |
| MEM | load/store `lat_mem` (+ `miss_penalty` on a load miss; a store miss does not wait). The dcache takes the next request 1 clk after a load hit's data, or `refill_busy` clk after a miss's first word; MMIO `lat_mmio`, no cache; store to UART_TX_DATA goes into the TX FIFO (`uart_tx_fifo` bytes, one byte per `uart_byte_cycles` on the wire, behind the boot loader's 0xaa with `-i`) and stalls only when the FIFO is full; load from UART_RX_DATA waits until the byte has arrived (loader's 0xaa done + `server_delay` + n x `uart_byte_cycles`); else `1` |
| WB | `lat_WB` |

### Written reg is ready when:
| case | ready |
| :-- | :-- |
| load                  | `e[MEM]` (`load_forward 0`: `e[WB]`) |
| non-load              | `e[EX]` |
| FPU op, float result  | `b[EX]` + `lat_*` + 1|
| if no forwarding, all | `e[WB]` |

### Branch prediction / Next instruction cycle starts at:
IF predicts the next pc; EX checks it.
- branch / JAL / return, predicted next pc right: `b[IF] + 1` (0 bubbles)
- branch / JAL / return, wrong:                   `e[EX]` (redirect, IF1 + IF2 + ID flushed, 3 bubbles)
- other JALR (never predicted):                   `e[EX]`
- else:                                           `b[IF] + 1`

| part | rule |
| :-- | :-- |
| BTB    | 512 entries, direct-mapped, index `pc[10:2]`, tag `pc[31:11]`, holds target + kind. Miss: predict `pc + 4` |
| PHT    | 256 x 2-bit counters, start `01`; taken if counter >= 2. Used only on BTB hit of a conditional branch |
| Bimodal / GShare | PHT index `pc[9:2]` / `pc[9:2] ^ GHR` (last `ghr_width` branch outcomes) |
| JAL    | BTB hit = always taken |
| RAS    | push `pc + 4` when rd is x1/x5; pop when JALR rs1 is x1/x5. Return = popping JALR with imm 0, predicted from RAS top. Full: drop oldest |
| update | BTB/PHT/GHR written at EX: seen by fetches from `e[EX]` (pending queue). RAS updated in program order |

Stat Report prints hit rate per kind (`bp branch`, `bp jal`, `bp return`, `bp jalr`) with `-t`.

With `-t`, Stat Report also prints `UART drained` (cycle the last TX byte is on the wire = end of a board run) and, with `-i`, `program send` (server.py `-p`: (4-byte length + program file) x `uart_byte_cycles`) and `server.py time` (program send start .. last byte received = `program send` + `UART drained`, clk and seconds at `clk_mhz`; boot loader time not counted); a warning appears if the program reads RX so late that the board's RX FIFO would have overflowed.

With `-t`, Stat Report also lists how many times each instruction ran, most executed first (`instr_cnt[]` in `Timing`; `stat_sort 0` in `config/opt.cfg` or `-t=nosort` keeps enum order, to diff two runs):
```
---- per-instr count ----
addi                    1420   37.19 %
lw                       975   25.54 %
```

#### Stat Report JSON
`-j` / `--json` writes the same numbers as JSON to `<program>.json` in the current dir (`-jFILE` / `--json=FILE` for another name), for compiler tests / CI; the text report on stderr stays.
Keys appear only when measured: without `-t` only `instr_count` and `config`; `uart_drained` only if the program sent UART TX; `program_send` and `server_py_time` only with `-i`.
```json
{
  "instr_count": 1265,
  "cycle_count": 1564,
  "cache": {"hits": 135, "total": 145, "percent": 93.10},
  "branch": {
    "branch": {"hits": 104, "total": 144, "percent": 72.22},
    "jal": {"hits": 28, "total": 34, "percent": 82.35},
    "return": {"hits": 0, "total": 3, "percent": 0.00}
  },
  "instr": {
    "addi": 723,
    ...
  },
  "config": {
    "lat_IF": 2,
    ...
  }
}
```
`branch` kinds: `branch`, `jal`, `return`, `jalr` (only kinds that ran); `instr` = per-instr count, and `config` = keys in `timing.cfg`, same order as the text report.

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

#### Core, 2026-11-23
`load_forward 0`: rows 2 and 3 off, a load's value reaches the consumer only through WB (row 4), so `lw x5`→`add.. x5` gets 2 bubbles and `lw x5`→`sw x5` 1 (store data is needed only at MEM).

### Config
`config/timing.cfg` (missing keys keep defaults in `config.hpp`)

`--config=FILE` (or `--config FILE`) reads FILE instead of `config/timing.cfg` and `config/opt.cfg`. FILE may hold the keys of both (`timing`, `log`, `debug`, `stat_sort` are the `opt.cfg` keys); command-line flags still override it. If FILE cannot be opened the sim exits with status 1.

| key | val |
| :-- | :-- |
| `lat_IF`       | 2 (IF1, IF2) |
| `lat_ID`       | 1 |
| `lat_alu`      | 1 |
| `lat_mem`      | 1 |
| `lat_WB`       | 1 |
| `lat_fadd`     | 3 |
| `lat_fmul`     | 1 |
| `lat_fdiv`     | 2 |
| `lat_fsqrt`    | 2 |
| `lat_fcmp`     | 1 |
| `lat_fcvt`     | 2 |
| `lat_fmv`      | 1 |
| `lat_fsgnj`    | 1 |
| `lat_floor`    | 1 |
| `lat_fbranch`  | 1 (fbeq/fbne/fblt/fbge; compared in EX like the int branches) |
| `lat_mmio`     | 1 |
| `uart_byte_cycles` | 1000 (100 MHz / 1 Mbaud, 10 bits x 100 clk; RX and TX) |
| `uart_rx_fifo` | 2048 (RX FIFO depth in bytes, fpu-memory docs/uart_protcol.md) |
| `uart_tx_fifo` | 256 (TX FIFO depth in bytes, fpu-memory docs/uart_protcol.md) |
| `server_delay` | 0 (clk from 0xaa leaving the wire to the first data byte starting; measure on board) |
| `clk_mhz`      | 100 (board min-rt run 2026-12-20; only for the seconds in the Stat Report) |
| `miss_penalty` | 51 (52 clk request to data, measured on board at 100 MHz with 64 B lines, 2026-12-21) |
| `refill_busy`  | 6 (clk after the first word of a miss until the dcache takes the next request; measured on board at 100 MHz, 2026-12-21) |
| `cache_ways`   | 2 (1 = direct-mapped; LRU replacement) |
| `cache_offset_bits` | 6 (line = 1 << 6 = 64 B) |
| `cache_index_bits`  | 8 (sets = 1 << 8 = 256; lines = sets x ways; 32 KiB, team memory_subsystem.sv) |
| `forward`      | 1 |
| `load_forward` | 0 (0 = load value from WB: 2 stalls, load->store data 1 stall) |
| `bp_enable`    | 1 (0 = every branch/jump waits for EX) |
| `use_gshare`   | 1 (0 = Bimodal, 1 = GShare) |
| `ghr_width`    | 8 (1..8) |
| `ras_enable`   | 1 |
| `ras_depth`    | 32 |
