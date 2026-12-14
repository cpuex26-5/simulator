#include "log.hpp"
#include <sstream>
#include <string>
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
static void FB (ostream &os, const char *m, Decoded d, uint32_t pc) { os << m << " f" << +d.rs1 << ", f" << +d.rs2 << ", "; phex(os, pc + d.imm); }   // float branch
static void FU (ostream &os, const char *m, Decoded d) { os << m << " f" << +d.rd << ", "; phex(os, (uint32_t)d.imm >> 12, 5); }                 // f <- upimm
static void FI (ostream &os, const char *m, Decoded d) { os << m << " f" << +d.rd << ", f" << +d.rs1 << ", "; phex(os, d.imm, 3); }              // f <- f, uimm

// ---- commit line: spike --log-commits field writers ----
static void xw(ostream &os, Decoded d) { if (d.rd) { os << " x" << left << setw(2) << +d.rd << right << " "; phex(os, reg[d.rd]); } }  // x0 write: not logged (spike)
static void fw(ostream &os, Decoded d) { os << " f" << left << setw(2) << +d.rd << right << " "; phex(os, freg[d.rd]); }
static void ld(ostream &os, ExecInfo info) { os << " mem "; phex(os, info.mem_addr); }
static void st(ostream &os, ExecInfo info, uint32_t v, int bytes) { os << " mem "; phex(os, info.mem_addr); os << " "; phex(os, v & (uint32_t)((1ull << (8 * bytes)) - 1), 2 * bytes); }

// mnemonic per Op, same order as enum class Op in sim.hpp
static const char *opname[] = {
    "lw", "addi", "slli", "slti",
    "sltiu", "xori", "srli", "srai", "ori", "andi", "auipc",
    "sw", "add", "sub", "sll", "slt", "sltu", "xor",
    "srl", "sra", "or", "and", "lui", "beq", "bne", "blt",
    "bge", "bltu", "bgeu", "jalr", "jal", "fadd.s", "fsub.s", "fmul.s",
    "fdiv.s", "fsqrt.s", "fmin.s", "fmax.s", "feq.s", "flt.s", "fle.s", "flw",
    "fsw", "fsgnj.s", "fsgnjn.s", "fsgnjx.s", "fcvt.w.s", "fcvt.s.w", "fmv.x.w", "fmv.w.x",
    "floor", "fbeq", "fbne", "fblt", "fbge", "flui", "flhi",
    "fence", "ecall", "ebreak", "invalid",
};
static_assert(sizeof(opname) / sizeof(opname[0]) == (int)Op::INVALID + 1, "opname must list every Op");
const char *op_name(Op op) { return opname[(int)op]; }

// plain = easy read for the debug TUI:
//   x2 = x2 + -96          x5 = mem[x2 + 12]          x5 < x6 ? 0x000001b8
//   x5 = 100 (li)          x10 = x15 (mv)             x1 = pc + 4, goto 0x00000190
static string plain(Decoded d, uint32_t pc) {
    auto x  = [](int r) { return "x" + to_string(r); };
    auto xs = [&](int r) { return r == 0 ? string("0") : x(r); };     // source x0 reads as 0
    auto f  = [](int r) { return "f" + to_string(r); };
    auto hx = [](uint32_t v) { ostringstream t; phex(t, v); return t.str(); };
    string rd = x(d.rd), a = xs(d.rs1), b = xs(d.rs2), imm = to_string(d.imm);
    string fd = f(d.rd), fa = f(d.rs1), fb = f(d.rs2);
    string mem = "mem[" + x(d.rs1) + (d.imm ? " + " + imm : "") + "]";
    string target = hx(pc + d.imm);
    auto link = [&](const string &to) { return d.rd == 0 ? "goto " + to : rd + " = pc + 4, goto " + to; };

    switch (d.op) {
    case Op::LW:     return rd + " = " + mem;

    case Op::ADDI:
        if (d.rd == 0 && d.rs1 == 0 && d.imm == 0) return "nop";
        if (d.rs1 == 0) return rd + " = " + imm;                     // li
        if (d.imm == 0) return rd + " = " + a;                       // mv
        return rd + " = " + a + " + " + imm;
    case Op::SLLI:   return rd + " = " + a + " << " + imm;
    case Op::SLTI:   return rd + " = (" + a + " < " + imm + ")";
    case Op::SLTIU:  return rd + " = (" + a + " <u " + imm + ")";
    case Op::XORI:   return rd + " = " + a + " ^ " + imm;
    case Op::SRLI:   return rd + " = " + a + " >> " + imm;
    case Op::SRAI:   return rd + " = " + a + " >>> " + imm;
    case Op::ORI:    return rd + " = " + a + " | " + imm;
    case Op::ANDI:   return rd + " = " + a + " & " + imm;

    case Op::AUIPC:  return rd + " = pc + " + hx(d.imm);
    case Op::LUI:    return rd + " = " + hx(d.imm);

    case Op::SW:     return mem + " = " + b;

    case Op::ADD:    return rd + " = " + a + " + " + b;
    case Op::SUB:    return rd + " = " + a + " - " + b;
    case Op::SLL:    return rd + " = " + a + " << " + b;
    case Op::SLT:    return rd + " = (" + a + " < " + b + ")";
    case Op::SLTU:   return rd + " = (" + a + " <u " + b + ")";
    case Op::XOR:    return rd + " = " + a + " ^ " + b;
    case Op::SRL:    return rd + " = " + a + " >> " + b;
    case Op::SRA:    return rd + " = " + a + " >>> " + b;
    case Op::OR:     return rd + " = " + a + " | " + b;
    case Op::AND:    return rd + " = " + a + " & " + b;

    case Op::BEQ:    return a + " == " + b + " ? " + target;
    case Op::BNE:    return a + " != " + b + " ? " + target;
    case Op::BLT:    return a + " < " + b + " ? " + target;
    case Op::BGE:    return a + " >= " + b + " ? " + target;
    case Op::BLTU:   return a + " <u " + b + " ? " + target;
    case Op::BGEU:   return a + " >=u " + b + " ? " + target;

    case Op::JAL:    return link(target);
    case Op::JALR:   return link(x(d.rs1) + (d.imm ? " + " + imm : ""));

    case Op::FADD:   return fd + " = " + fa + " + " + fb;
    case Op::FSUB:   return fd + " = " + fa + " - " + fb;
    case Op::FMUL:   return fd + " = " + fa + " * " + fb;
    case Op::FDIV:   return fd + " = " + fa + " / " + fb;
    case Op::FSQRT:  return fd + " = sqrt(" + fa + ")";
    case Op::FMIN:   return fd + " = min(" + fa + ", " + fb + ")";
    case Op::FMAX:   return fd + " = max(" + fa + ", " + fb + ")";
    case Op::FEQ:    return rd + " = (" + fa + " == " + fb + ")";
    case Op::FLT:    return rd + " = (" + fa + " < " + fb + ")";
    case Op::FLE:    return rd + " = (" + fa + " <= " + fb + ")";
    case Op::FSGNJ:  return d.rs1 == d.rs2 ? fd + " = " + fa  : fd + " = |" + fa + "| sign " + fb;          // fmv.s
    case Op::FSGNJN: return d.rs1 == d.rs2 ? fd + " = -" + fa : fd + " = |" + fa + "| sign -" + fb;        // fneg.s
    case Op::FSGNJX: return d.rs1 == d.rs2 ? fd + " = |" + fa + "|" : fd + " = |" + fa + "| sign " + fa + "^" + fb;   // fabs.s

    case Op::FLW:    return fd + " = " + mem;
    case Op::FSW:    return mem + " = " + fb;

    case Op::FCVT_W_S: return rd + " = (int) " + fa;
    case Op::FCVT_S_W: return fd + " = (float) " + a;
    case Op::FMV_X_W:  return rd + " = bits " + fa;
    case Op::FMV_W_X:  return fd + " = bits " + a;

    case Op::FLOOR:  return fd + " = floor(" + fa + ")";
    case Op::FBEQ:   return fa + " == " + fb + " ? " + target;
    case Op::FBNE:   return fa + " != " + fb + " ? " + target;
    case Op::FBLT:   return fa + " < " + fb + " ? " + target;
    case Op::FBGE:   return fa + " >= " + fb + " ? " + target;
    case Op::FLUI:   return fd + " = bits " + hx(d.imm);
    case Op::FLHI:   return fd + " = " + fa + " with low 12 bits " + hx(d.imm);

    case Op::FENCE:  return "fence (no-op)";
    case Op::ECALL:  return "ecall";
    case Op::EBREAK: return "ebreak";
    case Op::INVALID: break;
    }
    return "invalid " + hx(d.instr);
}

// instruction line, from Decoded (assembly)
// clean = aligned columns for the debug TUI:
//   addi     x2,  x2,  -96
//   fcvt.s.w f10, x5
//   blt      x5,  x6,  0x000001b8
void print_instr(ostream &os, Decoded d, uint32_t pc, InstrFmt fmt) {
    if (fmt == InstrFmt::plain) { os << plain(d, pc) << "\n"; return; }
    if (fmt == InstrFmt::clean) {
        ostringstream t;
        print_instr(t, d, pc);
        string s = t.str();
        if (!s.empty() && s.back() == '\n') s.pop_back();
        size_t sp = s.find(' ');
        if (sp == string::npos) { os << s << "\n"; return; }     // no operands
        string out = s.substr(0, sp);
        out.resize(max<size_t>(out.size() + 1, 9), ' ');        // mnemonic column: 9 wide
        string ops = s.substr(sp + 1);
        size_t at;
        while ((at = ops.find(", ")) != string::npos) {         // every operand but the last: "x2," in 5 wide
            string part = ops.substr(0, at + 1);
            part.resize(max<size_t>(part.size() + 1, 5), ' ');
            out += part;
            ops = ops.substr(at + 2);
        }
        os << out << ops << "\n";
        return;
    }
    switch (d.op) {
    case Op::LW:       LD(os, "lw", d);    break;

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

    case Op::FLOOR:    FF(os, "floor", d);    break;
    case Op::FBEQ:     FB(os, "fbeq", d, pc); break;
    case Op::FBNE:     FB(os, "fbne", d, pc); break;
    case Op::FBLT:     FB(os, "fblt", d, pc); break;
    case Op::FBGE:     FB(os, "fbge", d, pc); break;
    case Op::FLUI:     FU(os, "flui", d);     break;
    case Op::FLHI:     FI(os, "flhi", d);     break;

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
    case Op::LW:       xw(os, d); ld(os, info);  break;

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

    case Op::FLOOR:
    case Op::FLUI:
    case Op::FLHI:     fw(os, d);  break;
    case Op::FBEQ:
    case Op::FBNE:
    case Op::FBLT:
    case Op::FBGE:     break;   // no write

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