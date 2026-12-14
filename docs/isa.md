# ISA

Instructions the simulator decodes (`src/sim.hpp`, `enum class Op`) and the MMIO addresses it maps (Table 3). Instruction table layout follows Harris & Harris, *Digital Design and Computer Architecture: RISC-V Edition*, Appendix B.

- **imm**: signed immediate in imm<sub>11:0</sub>
- **uimm**: 5-bit unsigned immediate in imm<sub>4:0</sub>
- **upimm**: 20 upper bits of a 32-bit immediate, in imm<sub>31:12</sub>
- **Address**: memory address: rs1 + SignExt(imm<sub>11:0</sub>)
- **[Address]**: data at memory location Address
- **BTA**: branch target address: PC + SignExt({imm<sub>12:1</sub>, 1'b0})
- **JTA**: jump target address: PC + SignExt({imm<sub>20:1</sub>, 1'b0})
- **label**: text indicating instruction address
- **SignExt**: value sign-extended to 32 bits
- **ZeroExt**: value zero-extended to 32 bits

## Table 1 RV32I: integer instructions

| op | funct3 | funct7 | Type | Instruction | Description | Operation |
|---|---|---|---|---|---|---|
| 0000011 (3) | 000 | – | I | `lb rd, imm(rs1)` | load byte | rd = SignExt([Address]<sub>7:0</sub>) |
| 0000011 (3) | 001 | – | I | `lh rd, imm(rs1)` | load half | rd = SignExt([Address]<sub>15:0</sub>) |
| 0000011 (3) | 010 | – | I | `lw rd, imm(rs1)` | load word | rd = [Address]<sub>31:0</sub> |
| 0000011 (3) | 100 | – | I | `lbu rd, imm(rs1)` | load byte unsigned | rd = ZeroExt([Address]<sub>7:0</sub>) |
| 0000011 (3) | 101 | – | I | `lhu rd, imm(rs1)` | load half unsigned | rd = ZeroExt([Address]<sub>15:0</sub>) |
| 0001111 (15) | 000 | – | I | `fence` | memory ordering | no-op (single core) |
| 0010011 (19) | 000 | – | I | `addi rd, rs1, imm` | add immediate | rd = rs1 + SignExt(imm) |
| 0010011 (19) | 001 | 0000000\* | I | `slli rd, rs1, uimm` | shift left logical immediate | rd = rs1 << uimm |
| 0010011 (19) | 010 | – | I | `slti rd, rs1, imm` | set less than immediate | rd = (rs1 < SignExt(imm)) |
| 0010011 (19) | 011 | – | I | `sltiu rd, rs1, imm` | set less than imm. unsigned | rd = (rs1 < SignExt(imm)) |
| 0010011 (19) | 100 | – | I | `xori rd, rs1, imm` | xor immediate | rd = rs1 ^ SignExt(imm) |
| 0010011 (19) | 101 | 0000000\* | I | `srli rd, rs1, uimm` | shift right logical immediate | rd = rs1 >> uimm |
| 0010011 (19) | 101 | 0100000\* | I | `srai rd, rs1, uimm` | shift right arithmetic imm. | rd = rs1 >>> uimm |
| 0010011 (19) | 110 | – | I | `ori rd, rs1, imm` | or immediate | rd = rs1 \| SignExt(imm) |
| 0010011 (19) | 111 | – | I | `andi rd, rs1, imm` | and immediate | rd = rs1 & SignExt(imm) |
| 0010111 (23) | – | – | U | `auipc rd, upimm` | add upper immediate to PC | rd = {upimm, 12'b0} + PC |
| 0100011 (35) | 000 | – | S | `sb rs2, imm(rs1)` | store byte | [Address]<sub>7:0</sub> = rs2<sub>7:0</sub> |
| 0100011 (35) | 001 | – | S | `sh rs2, imm(rs1)` | store half | [Address]<sub>15:0</sub> = rs2<sub>15:0</sub> |
| 0100011 (35) | 010 | – | S | `sw rs2, imm(rs1)` | store word | [Address]<sub>31:0</sub> = rs2 |
| 0110011 (51) | 000 | 0000000 | R | `add rd, rs1, rs2` | add | rd = rs1 + rs2 |
| 0110011 (51) | 000 | 0100000 | R | `sub rd, rs1, rs2` | sub | rd = rs1 − rs2 |
| 0110011 (51) | 001 | 0000000 | R | `sll rd, rs1, rs2` | shift left logical | rd = rs1 << rs2<sub>4:0</sub> |
| 0110011 (51) | 010 | 0000000 | R | `slt rd, rs1, rs2` | set less than | rd = (rs1 < rs2) |
| 0110011 (51) | 011 | 0000000 | R | `sltu rd, rs1, rs2` | set less than unsigned | rd = (rs1 < rs2) |
| 0110011 (51) | 100 | 0000000 | R | `xor rd, rs1, rs2` | xor | rd = rs1 ^ rs2 |
| 0110011 (51) | 101 | 0000000 | R | `srl rd, rs1, rs2` | shift right logical | rd = rs1 >> rs2<sub>4:0</sub> |
| 0110011 (51) | 101 | 0100000 | R | `sra rd, rs1, rs2` | shift right arithmetic | rd = rs1 >>> rs2<sub>4:0</sub> |
| 0110011 (51) | 110 | 0000000 | R | `or rd, rs1, rs2` | or | rd = rs1 \| rs2 |
| 0110011 (51) | 111 | 0000000 | R | `and rd, rs1, rs2` | and | rd = rs1 & rs2 |
| 0110111 (55) | – | – | U | `lui rd, upimm` | load upper immediate | rd = {upimm, 12'b0} |
| 1100011 (99) | 000 | – | B | `beq rs1, rs2, label` | branch if = | if (rs1 == rs2) PC = BTA |
| 1100011 (99) | 001 | – | B | `bne rs1, rs2, label` | branch if ≠ | if (rs1 ≠ rs2) PC = BTA |
| 1100011 (99) | 100 | – | B | `blt rs1, rs2, label` | branch if < | if (rs1 < rs2) PC = BTA |
| 1100011 (99) | 101 | – | B | `bge rs1, rs2, label` | branch if ≥ | if (rs1 ≥ rs2) PC = BTA |
| 1100011 (99) | 110 | – | B | `bltu rs1, rs2, label` | branch if < unsigned | if (rs1 < rs2) PC = BTA |
| 1100011 (99) | 111 | – | B | `bgeu rs1, rs2, label` | branch if ≥ unsigned | if (rs1 ≥ rs2) PC = BTA |
| 1100111 (103) | 000 | – | I | `jalr rd, rs1, imm` | jump and link register | PC = rs1 + SignExt(imm), rd = PC + 4 |
| 1101111 (111) | – | – | J | `jal rd, label` | jump and link | PC = JTA, rd = PC + 4 |
| 1110011 (115) | 000 | – | I | `ecall` | transfer control to OS (imm=0) | team-defined |
| 1110011 (115) | 000 | – | I | `ebreak` | transfer control to debugger (imm=1) | team-defined |

\* encoded in instr<sub>31:25</sub>, the upper seven bits of the immediate field

## Table 2 RVF: single-precision floating-point instructions

| op | funct3 | funct7 | rs2 | Type | Instruction | Description | Operation |
|---|---|---|---|---|---|---|---|
| 1010011 (83) | rm | 00000, fmt | – | R | `fadd fd, fs1, fs2` | add | fd = fs1 + fs2 |
| 1010011 (83) | rm | 00001, fmt | – | R | `fsub fd, fs1, fs2` | subtract | fd = fs1 − fs2 |
| 1010011 (83) | rm | 00010, fmt | – | R | `fmul fd, fs1, fs2` | multiply | fd = fs1 * fs2 |
| 1010011 (83) | rm | 00011, fmt | – | R | `fdiv fd, fs1, fs2` | divide | fd = fs1 / fs2 |
| 1010011 (83) | rm | 01011, fmt | 00000 | R | `fsqrt fd, fs1` | square root | fd = sqrt(fs1) |
| 1010011 (83) | 000 | 00100, fmt | – | R | `fsgnj fd, fs1, fs2` | sign injection | fd = fs1, sign = sign(fs2) |
| 1010011 (83) | 001 | 00100, fmt | – | R | `fsgnjn fd, fs1, fs2` | negate sign injection | fd = fs1, sign = -sign(fs2) |
| 1010011 (83) | 010 | 00100, fmt | – | R | `fsgnjx fd, fs1, fs2` | xor sign injection | fd = fs1, sign = sign(fs2) ^ sign(fs1) |
| 1010011 (83) | 000 | 00101, fmt | – | R | `fmin fd, fs1, fs2` | min | fd = min(fs1, fs2) |
| 1010011 (83) | 001 | 00101, fmt | – | R | `fmax fd, fs1, fs2` | max | fd = max(fs1, fs2) |
| 1010011 (83) | 010 | 10100, fmt | – | R | `feq rd, fs1, fs2` | compare = | rd = (fs1 == fs2) |
| 1010011 (83) | 001 | 10100, fmt | – | R | `flt rd, fs1, fs2` | compare < | rd = (fs1 < fs2) |
| 1010011 (83) | 000 | 10100, fmt | – | R | `fle rd, fs1, fs2` | compare ≤ | rd = (fs1 ≤ fs2) |
| 0000111 (7) | 010 | – | – | I | `flw fd, imm(rs1)` | load float | fd = [Address]<sub>31:0</sub> |
| 0100111 (39) | 010 | – | – | S | `fsw fs2, imm(rs1)` | store float | [Address]<sub>31:0</sub> = fs2 |
| 1010011 (83) | rm | 1100000 | 00000 | R | `fcvt.w.s rd, fs1` | convert to integer | rd = integer(fs1) |
| 1010011 (83) | rm | 1101000 | 00000 | R | `fcvt.s.w fd, rs1` | convert int to float | fd = float(rs1) |
| 1010011 (83) | 000 | 1110000 | 00000 | R | `fmv.x.w rd, fs1` | move to integer register | rd = fs1 |
| 1010011 (83) | 000 | 1111000 | 00000 | R | `fmv.w.x fd, rs1` | move to f.p. register | fd = rs1 |
| 1010011 (83) | 000 | 0100000 | 00000 | R | `floor fd, fs1` | round down, result is a float | fd = floor(fs1) |
| 1111011 (123) | 000 | – | – | B | `fbeq fs1, fs2, label` | float branch if = | if (fs1 == fs2) PC = BTA |
| 1111011 (123) | 001 | – | – | B | `fbne fs1, fs2, label` | float branch if ≠ | if (fs1 ≠ fs2) PC = BTA |
| 1111011 (123) | 100 | – | – | B | `fblt fs1, fs2, label` | float branch if < | if (fs1 < fs2) PC = BTA |
| 1111011 (123) | 101 | – | – | B | `fbge fs1, fs2, label` | float branch if ≥ | if (fs1 ≥ fs2) PC = BTA |
| 0001011 (11) | – | – | – | U | `flui fd, upimm` | float load upper immediate | fd = {upimm, 12'b0} |
| 0101011 (43) | 000 | – | – | I | `flhi fd, fs1, uimm` | float load lower immediate (uimm = 12 bits here, zero-extended) | fd = {fs1<sub>31:12</sub>, uimm} |

fs1, fs2, fd: floating-point registers, encoded in fields rs1, rs2, and rd. fmt: precision (single = 00<sub>2</sub>). rm: rounding mode (0 = to nearest, 1 = toward zero, 2 = down, 3 = up, 4 = to nearest (max magnitude), 7 = dynamic).

All fmt is 00 (float, single precision) (.s).

## Table 3 MMIO addresses

MMIO (memory-mapped I/O): the program talks to devices with ordinary `lw` / `sw` at fixed addresses instead of special I/O instructions. Every address `0xffff_xxxx` goes to the MMIO devices (UART and 7-segment display), not to data memory or the cache. Same map as the team's `fpu-memory/mmio/mmio_controller.sv`.

| address | name | access | description |
| :-- | :-- | :-- | :-- |
| `0xffff_0000` | UART_TX_DATA  | write [7:0]  | send one byte over UART |
| `0xffff_0004` | UART_RX_DATA  | read [7:0]   | receive one byte from UART |
| `0xffff_0008` | UART_STATUS   | read [3:0]   | UART state flags |
| `0xffff_0010` | SEVENSEG_DATA | write [31:0] | value shown on the 7-segment display |

UART_STATUS bits: bit0 RX_VALID (an unread byte is waiting), bit1 TX_READY (TX can take a new byte), bit2 RX_ERROR (framing error), bit3 RX_OVERRUN (a byte was lost).
