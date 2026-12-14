#pragma once            // guard: safe to include many times
#include <cstdint>

#define IMEM_WORDS (1 << 16)        // sim instruction memory: 64Ki instrs = 256 KiB, room past the board
#define BOARD_IMEM_BYTES (64 << 10) // board IMEM: 64 KiB = 16Ki instrs; a bigger program warns, runs on
#define DMEM_BYTES (128 << 20)      // data memory: 128 MB (DDR2)
#define DATA_BASE 0x00100000        // TODO: from team memory map

// UART & 7seg (MMIO)
#define UART_TX_DATA 0xffff0000     // write: bits [7:0]
#define UART_RX_DATA 0xffff0004     // read: bits [7:0]
#define UART_STATUS 0xffff0008      // read: bits [3:0] = {RX_OVERRUN, RX_ERROR, TX_READY, RX_VALID}
#define SEVENSEG_DATA 0xffff0010    // write: bits [31:0]

#define ENTRY 0x00000000

#define SP 2                        // stack pointer x2: start code sets it to the end of DMEM, grows down
#define HP 3                        // heap pointer x3 (gp): hamal regHp = Gp (Emit.hs), grows up

enum class Op : uint8_t {
    // 0000011 (3)   I-type   loads
    LW,       // rd = [Address]31:0                    load word

    // 0010011 (19)  I-type   ALU immediate
    ADDI,     // rd = rs1 + SignExt(imm)               add immediate
    SLLI,     // rd = rs1 << uimm                      shift left logical immediate
    SLTI,     // rd = (rs1 < SignExt(imm))             set less than immediate
    SLTIU,    // rd = (rs1 < SignExt(imm))             set less than imm. unsigned
    XORI,     // rd = rs1 ^ SignExt(imm)               xor immediate
    SRLI,     // rd = rs1 >> uimm                      shift right logical immediate
    SRAI,     // rd = rs1 >>> uimm                     shift right arithmetic imm.
    ORI,      // rd = rs1 | SignExt(imm)               or immediate
    ANDI,     // rd = rs1 & SignExt(imm)               and immediate

    // 0010111 (23)  U-type
    AUIPC,    // rd = {upimm, 12'b0} + PC              add upper immediate to PC

    // 0100011 (35)  S-type   stores
    SW,       // [Address]31:0 = rs2                   store word

    // 0110011 (51)  R-type   ALU register
    ADD,      // rd = rs1 + rs2                        add
    SUB,      // rd = rs1 - rs2                        sub
    SLL,      // rd = rs1 << rs2 4:0                   shift left logical
    SLT,      // rd = (rs1 < rs2)                      set less than
    SLTU,     // rd = (rs1 < rs2)                      set less than unsigned
    XOR,      // rd = rs1 ^ rs2                        xor
    SRL,      // rd = rs1 >> rs2 4:0                   shift right logical
    SRA,      // rd = rs1 >>> rs2 4:0                  shift right arithmetic
    OR,       // rd = rs1 | rs2                        or
    AND,      // rd = rs1 & rs2                        and

    // 0110111 (55)  U-type
    LUI,      // rd = {upimm, 12'b0}                   load upper immediate

    // 1100011 (99)  B-type   branches
    BEQ,      // if (rs1 == rs2) PC = BTA              branch if =
    BNE,      // if (rs1 != rs2) PC = BTA              branch if ≠
    BLT,      // if (rs1 <  rs2) PC = BTA              branch if <
    BGE,      // if (rs1 >= rs2) PC = BTA              branch if ≥
    BLTU,     // if (rs1 <  rs2) PC = BTA              branch if < unsigned
    BGEU,     // if (rs1 >= rs2) PC = BTA              branch if ≥ unsigned

    // 1100111 (103) I-type
    JALR,     // PC = rs1 + SignExt(imm), rd = PC + 4  jump and link register

    // 1101111 (111) J-type
    JAL,      // PC = JTA, rd = PC + 4                 jump and link

    // ---- RV32F subset (team-adopted) ----

    // 1010011 (83)  R-type   f.p. arithmetic / compare   (funct7 = funct5, fmt=00)
    FADD,     // fd = fs1 + fs2                        add
    FSUB,     // fd = fs1 - fs2                        subtract
    FMUL,     // fd = fs1 * fs2                        multiply
    FDIV,     // fd = fs1 / fs2                        divide
    FSQRT,    // fd = sqrt(fs1)                        square root
    FMIN,     // fd = min(fs1, fs2)                    min
    FMAX,     // fd = max(fs1, fs2)                    max
    FEQ,      // rd = (fs1 == fs2)                     compare =
    FLT,      // rd = (fs1 < fs2)                      compare <
    FLE,      // rd = (fs1 <= fs2)                     compare ≤

    // 0000111 (7)   I-type
    FLW,      // fd = [Address]31:0                    load float

    // 0100111 (39)  S-type
    FSW,      // [Address]31:0 = fs2                   store float

    // 1010011 (83)  R-type   conversion / move
    FSGNJ,    // fd = fs1, sign = sign(fs2)            sign injection
    FSGNJN,   // fd = fs1, sign = -sign(fs2)           negate sign injection
    FSGNJX,   // fd = fs1, sign = sign(fs2) ^ sign(fs1) xor sign injection
    FCVT_W_S, // rd = integer(fs1)                     convert to integer
    FCVT_S_W, // fd = float(rs1)                       convert int to float
    FMV_X_W,  // rd = fs1                              move to integer register
    FMV_W_X,  // fd = rs1                              move to f.p. register

    // ---- team instructions (isa v0.2.0) ----

    // 1010011 (83)  R-type
    FLOOR,    // fd = floor(fs1)                       round down, result is a float

    // 1111011 (123) B-type   float branches
    FBEQ,     // if (fs1 == fs2) PC = BTA              float branch if =
    FBNE,     // if (fs1 != fs2) PC = BTA              float branch if ≠
    FBLT,     // if (fs1 <  fs2) PC = BTA              float branch if <
    FBGE,     // if (fs1 >= fs2) PC = BTA              float branch if ≥

    // 0001011 (11)  U-type
    FLUI,     // fd = {upimm, 12'b0}                   float load upper immediate

    // 0101011 (43)  I-type
    FLHI,     // fd = {fs1[31:12], uimm}               float load lower immediate (12 bits, zero-extended)

    // not in table: system (1110011 / 0001111) + decoder fallback
    FENCE,    // memory ordering; no-op in single-core sim
    ECALL,    // environment call: team-defined (I/O / halt)
    EBREAK,   // breakpoint: common choice = halt
    INVALID   // unrecognised instruction word → stop with error
}; 

struct Decoded  { uint32_t instr; Op op; uint8_t rd, rs1, rs2; int32_t imm; };  // output of decode()
struct ExecInfo { bool taken, is_mem, is_store; uint32_t pc, mem_addr, next_pc; };  // execution info for timing and log

extern uint32_t imem[IMEM_WORDS];
extern uint8_t *dmem;
extern uint32_t prog_bytes;
extern uint32_t reg[32], freg[32], pc;
extern bool halted;
extern bool abnormal;
extern uint64_t instr_count;

void fault(const char *fmt, ...) __attribute__((format(printf, 1, 2)));