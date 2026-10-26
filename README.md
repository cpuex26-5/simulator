## How to use
`make`, then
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
| `watch <addr>`            | stop just before a **store** touches addr, not cleared when hit, one at a time |
| `awatch <addr>`           | stop just before a **load or store** touches addr, not cleared when hit, one at a time |
| `r`                       | dump all 32 reg[], 4 per row |
| `f`                       | dump all 32 freg[], bit + float value, 2 per row |
| `h`                       | help docs |
| `q`, Ctrl-D               | quit |

Note: Current watch and awatch do not stop at the current instruction.