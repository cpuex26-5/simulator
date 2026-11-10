#include "log.hpp"
#include <iostream>
#include <iomanip>
using namespace std;

/*
$ spike --isa=rv32i --log-commits
core   0: 3 0x80000004 (0x67850513) x10 0x12345678
core   0: 3 0x80000010 (0x00a5a023) mem 0x8000001c 0x12345678
core   0: 3 0x80000014 (0x0005a603) x12 0x12345678 mem 0x8000001c

core   .: . pc         (encoded instr)  reg     val                     [any write to reg]
core   .: . pc         (encoded instr)  mem     addr    val             [store]
core   .: . pc         (encoded instr)  reg     val     mem     addr    [load]
*/

// 0x + `digits` hex digits, zero-padded
void phex(ostream &os, uint32_t x, int digits) {
    os << "0x" << setfill('0') << setw(digits) << hex << x << dec << setfill(' ');
}

// ---- instruction line: assembly text per format ----
static void R  (ostream &os, const char *m, Decoded d) { os << m << " x" << +d.rd << ", x" << +d.rs1 << ", x" << +d.rs2; }
static void I  (ostream &os, const char *m, Decoded d) { os << m << " x" << +d.rd << ", x" << +d.rs1 << ", " << d.imm; }
static void LD (ostream &os, const char *m, Decoded d) { os << m << " x" << +d.rd << ", " << d.imm << "(x" << +d.rs1 << ")"; }
static void ST (ostream &os, const char *m, Decoded d) { os << m << " x" << +d.rs2 << ", " << d.imm << "(x" << +d.rs1 << ")"; }
static void U  (ostream &os, const char *m, Decoded d) { os << m << " x" << +d.rd << ", "; phex(os, (uint32_t)d.imm >> 12, 5); }
static void B  (ostream &os, const char *m, Decoded d, uint32_t pc) { os << m << " x" << +d.rs1 << ", x" << +d.rs2 << ", "; phex(os, pc + d.imm); }
static void J  (ostream &os, const char *m, Decoded d, uint32_t pc) { os << m << " x" << +d.rd << ", "; phex(os, pc + d.imm); }
static void FR (ostream &os, const char *m, Decoded d) { os << m << " f" << +d.rd << ", f" << +d.rs1 << ", f" << +d.rs2; }   // f <- f, f
static void FC (ostream &os, const char *m, Decoded d) { os << m << " x" << +d.rd << ", f" << +d.rs1 << ", f" << +d.rs2; }   // x <- f, f (compare)
static void FLD(ostream &os, const char *m, Decoded d) { os << m << " f" << +d.rd << ", " << d.imm << "(x" << +d.rs1 << ")"; }
static void FST(ostream &os, const char *m, Decoded d) { os << m << " f" << +d.rs2 << ", " << d.imm << "(x" << +d.rs1 << ")"; }
static void XF (ostream &os, const char *m, Decoded d) { os << m << " x" << +d.rd << ", f" << +d.rs1; }                      // x <- f
static void FX (ostream &os, const char *m, Decoded d) { os << m << " f" << +d.rd << ", x" << +d.rs1; }                      // f <- x
static void FF (ostream &os, const char *m, Decoded d) { os << m << " f" << +d.rd << ", f" << +d.rs1; }                      // f <- f

// ---- commit line: spike --log-commits field writers ----
static void xw(ostream &os, Decoded d) { if (d.rd) { os << " x" << left << setw(2) << +d.rd << right << " "; phex(os, reg[d.rd]); } }  // x0 write: not logged (spike)
static void fw(ostream &os, Decoded d) { os << " f" << left << setw(2) << +d.rd << right << " "; phex(os, freg[d.rd]); }
static void ld(ostream &os, ExecInfo info) { os << " mem "; phex(os, info.mem_addr); }
static void st(ostream &os, ExecInfo info, uint32_t v, int bytes) { os << " mem "; phex(os, info.mem_addr); os << " "; phex(os, v & (uint32_t)((1ull << (8 * bytes)) - 1), 2 * bytes); }

// instruction line, from Decoded (assembly)
void print_instr(ostream &os, Decoded d, uint32_t pc) {
    switch (d.op) {
    case Op::LB:       LD(os, "lb", d);    break;
    case Op::LH:       LD(os, "lh", d);    break;
    case Op::LW:       LD(os, "lw", d);    break;
    case Op::LBU:      LD(os, "lbu", d);   break;
    case Op::LHU:      LD(os, "lhu", d);   break;

    case Op::ADDI:     I(os, "addi", d);   break;
    case Op::SLLI:     I(os, "slli", d);   break;
    case Op::SLTI:     I(os, "slti", d);   break;
    case Op::SLTIU:    I(os, "sltiu", d);  break;
    case Op::XORI:     I(os, "xori", d);   break;
    case Op::SRLI:     I(os, "srli", d);   break;
    case Op::SRAI:     I(os, "srai", d);   break;
    case Op::ORI:      I(os, "ori", d);    break;
    case Op::ANDI:     I(os, "andi", d);   break;

    case Op::AUIPC:    U(os, "auipc", d);  break;

    case Op::SB:       ST(os, "sb", d);    break;
    case Op::SH:       ST(os, "sh", d);    break;
    case Op::SW:       ST(os, "sw", d);    break;

    case Op::ADD:      R(os, "add", d);    break;
    case Op::SUB:      R(os, "sub", d);    break;
    case Op::SLL:      R(os, "sll", d);    break;
    case Op::SLT:      R(os, "slt", d);    break;
    case Op::SLTU:     R(os, "sltu", d);   break;
    case Op::XOR:      R(os, "xor", d);    break;
    case Op::SRL:      R(os, "srl", d);    break;
    case Op::SRA:      R(os, "sra", d);    break;
    case Op::OR:       R(os, "or", d);     break;
    case Op::AND:      R(os, "and", d);    break;

    case Op::LUI:      U(os, "lui", d);    break;

    case Op::BEQ:      B(os, "beq", d, pc);   break;
    case Op::BNE:      B(os, "bne", d, pc);   break;
    case Op::BLT:      B(os, "blt", d, pc);   break;
    case Op::BGE:      B(os, "bge", d, pc);   break;
    case Op::BLTU:     B(os, "bltu", d, pc);  break;
    case Op::BGEU:     B(os, "bgeu", d, pc);  break;

    case Op::JALR:     LD(os, "jalr", d);          break;   // jalr rd, imm(rs1)

    case Op::JAL:      J(os, "jal", d, pc);   break;

    case Op::FADD:     FR(os, "fadd.s", d);  break;
    case Op::FSUB:     FR(os, "fsub.s", d);  break;
    case Op::FMUL:     FR(os, "fmul.s", d);  break;
    case Op::FDIV:     FR(os, "fdiv.s", d);  break;
    case Op::FSQRT:    FF(os, "fsqrt.s", d); break;
    case Op::FSGNJ:    FR(os, "fsgnj.s", d); break;
    case Op::FSGNJN:   FR(os, "fsgnjn.s", d); break;
    case Op::FSGNJX:   FR(os, "fsgnjx.s", d); break;
    case Op::FMIN:     FR(os, "fmin.s", d);  break;
    case Op::FMAX:     FR(os, "fmax.s", d);  break;
    case Op::FEQ:      FC(os, "feq.s", d);   break;
    case Op::FLT:      FC(os, "flt.s", d);   break;
    case Op::FLE:      FC(os, "fle.s", d);   break;

    case Op::FLW:      FLD(os, "flw", d);    break;

    case Op::FSW:      FST(os, "fsw", d);    break;

    case Op::FCVT_W_S: XF(os, "fcvt.w.s", d); break;
    case Op::FCVT_S_W: FX(os, "fcvt.s.w", d); break;
    case Op::FMV_X_W:  XF(os, "fmv.x.w", d);  break;
    case Op::FMV_W_X:  FX(os, "fmv.w.x", d);  break;

    // TODO: What to do?
    case Op::FENCE: 
    case Op::ECALL:
    case Op::EBREAK:
    case Op::INVALID:
    }
    os << "\n";
}

// commit line: pc (encoded instr) [reg val] [mem addr [val]]
void print_commit(ostream &os, Decoded d, ExecInfo info) {
    phex(os, info.pc); os << " ("; phex(os, d.instr); os << ")";
    switch (d.op) {
    case Op::LB:
    case Op::LH:
    case Op::LW:
    case Op::LBU:
    case Op::LHU:      xw(os, d); ld(os, info);  break;

    case Op::ADDI:
    case Op::SLLI:
    case Op::SLTI:
    case Op::SLTIU:
    case Op::XORI:
    case Op::SRLI:
    case Op::SRAI:
    case Op::ORI:
    case Op::ANDI:     xw(os, d);  break;

    case Op::AUIPC:    xw(os, d);  break;

    case Op::SB:       st(os, info, reg[d.rs2], 1);  break;
    case Op::SH:       st(os, info, reg[d.rs2], 2);  break;
    case Op::SW:       st(os, info, reg[d.rs2], 4);  break;

    case Op::ADD:
    case Op::SUB:
    case Op::SLL:
    case Op::SLT:
    case Op::SLTU:
    case Op::XOR:
    case Op::SRL:
    case Op::SRA:
    case Op::OR:
    case Op::AND:      xw(os, d);  break;

    case Op::LUI:      xw(os, d);  break;

    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU:     break;   // no write

    case Op::JALR:     xw(os, d);  break;

    case Op::JAL:      xw(os, d);  break;

    case Op::FADD:
    case Op::FSUB:
    case Op::FMUL:
    case Op::FDIV:
    case Op::FSQRT:
    case Op::FSGNJ:
    case Op::FSGNJN:
    case Op::FSGNJX:
    case Op::FMIN:
    case Op::FMAX:     fw(os, d);  break;
    case Op::FEQ:
    case Op::FLT:
    case Op::FLE:      xw(os, d);  break;   // compare result -> x reg

    case Op::FLW:      fw(os, d); ld(os, info);  break;

    case Op::FSW:      st(os, info, freg[d.rs2], 4);  break;

    case Op::FCVT_W_S:
    case Op::FMV_X_W:  xw(os, d);  break;   // -> x reg
    case Op::FCVT_S_W:
    case Op::FMV_W_X:  fw(os, d);  break;   // -> f reg

    // TODO: what to do?
    case Op::FENCE: 
    case Op::ECALL:
    case Op::EBREAK:
    case Op::INVALID:
    }
    os << "\n";
}

void print_timing(ostream &os, uint64_t b[5]) {
    for (int i=0; i<5; i++) os << setw(6) << b[i];
    os << "\n";
}

void Log::commit(Decoded d, ExecInfo info, uint64_t b[5]) {
    print_instr(f, d, info.pc);
    print_commit(f, d, info);
    if (b[4]) print_timing(f, b);
    f << "\n";
}