#include "execute.hpp"
#include "fpu.hpp"
#include "mmio.hpp"
#include <cstdio>
#include <cstring>

// pc is a BYTE address (RISC-V standard): next instruction = pc + 4,
// branch/jump offsets in imm are bytes, fetch is imem[pc >> 2].
// Memory is little-endian, like RISC-V.

static void mem_fault(uint32_t addr) {
    fault("memory access out of range: addr=0x%08x pc=0x%08x\n", addr, pc);
}

// jump target check: word-aligned, inside the loaded program image.
// The .bin has no text/data split, so "text" = [ENTRY, end of image), capped at IMEM.
static bool jump_ok(uint32_t target) {
    uint32_t end = prog_bytes < IMEM_WORDS * 4 ? prog_bytes : IMEM_WORDS * 4;
    if (target & 3)
        fault("jump target not word-aligned: target=0x%08x pc=0x%08x\n", target, pc);
    else if (target >= end)
        fault("jump target outside text: target=0x%08x pc=0x%08x (text 0x%08x-0x%08x)\n",
              target, pc, ENTRY, end);
    else
        return true;
    return false;
}

// MMIO range but not a readable/writable register for this direction
static void mmio_fault(uint32_t addr, const char *op) {
    fault("MMIO: invalid %s at addr=0x%08x pc=0x%08x (wrong direction or unmapped)\n", op, addr, pc);
}

// misaligned access check: DMEM is word-addressed with byte strobes (fpu-memory),
// so a word must start at a multiple of 4 and a half at a multiple of 2
static bool aligned(uint32_t addr, int bytes, const char *op) {
    if ((addr & (bytes - 1)) == 0) return true;
    fault("misaligned %s: addr=0x%08x size=%d pc=0x%08x\n", op, addr, bytes, pc);
    return false;
}

// per DMEM byte: stored yet? (board never initializes DMEM; load of unwritten byte warns)
static bool written[DMEM_BYTES];

static uint32_t load(uint32_t addr, int bytes) {
    if (!aligned(addr, bytes, "load")) return 0;
    switch (addr) {
    case UART_RX_DATA:      return uart_rx();           // MMIO read bits[7:0] from uart
    case UART_STATUS:       return uart_status();       // MMIO read 4-bit status
    }
    if (addr >= 0xffff0000) { mmio_fault(addr, "load"); return 0; }
    if ((uint64_t)addr + bytes > DMEM_BYTES) { mem_fault(addr); return 0; }
    for (int i = 0; i < bytes; i++)
        if (!written[addr + i]) {
            fprintf(stderr, "warning: load before any store: addr=0x%08x size=%d pc=0x%08x\n", addr, bytes, pc);
            break;
        }
    uint32_t v = 0;
    std::memcpy(&v, dmem + addr, bytes);
    return v;
}

static void store(uint32_t addr, uint32_t v, int bytes) {
    if (!aligned(addr, bytes, "store")) return;
    switch (addr) {
    case UART_TX_DATA:      uart_tx(v & 0xff); return;     // MMIO write bits[7:0] from uart
    case SEVENSEG_DATA:     seven_seg(v); return;          // 7seg write bits[31:0]
    }
    if (addr >= 0xffff0000) { mmio_fault(addr, "store"); return; }
    if ((uint64_t)addr + bytes > DMEM_BYTES) { mem_fault(addr); return; }
    for (int i = 0; i < bytes; i++) written[addr + i] = true;
    std::memcpy(dmem + addr, &v, bytes);
}

ExecInfo execute(const Decoded& d) {
    ExecInfo info = { .pc = pc };
    uint32_t next_pc = pc + 4;

    uint32_t a  = reg[d.rs1];                 // rs1 value
    uint32_t b  = reg[d.rs2];                 // rs2 value
    uint32_t fa = freg[d.rs1];                // fs1 bits
    uint32_t fb = freg[d.rs2];                // fs2 bits
    uint32_t addr = a + d.imm;                // load/store address (I/S-type)

    switch (d.op) {
    // ---- loads (0000011) ----
    case Op::LB:  reg[d.rd] = (int32_t)(int8_t) load(addr, 1); info.is_mem = true; info.mem_addr = addr; break;
    // (int32_t)(int8_t) receives 1-byte int as signed int8_t first, then preserve the sign while bit-extended with (int32_t)
    case Op::LH:  reg[d.rd] = (int32_t)(int16_t)load(addr, 2); info.is_mem = true; info.mem_addr = addr; break;
    case Op::LW:  reg[d.rd] =                   load(addr, 4); info.is_mem = true; info.mem_addr = addr; break;
    case Op::LBU: reg[d.rd] = (uint8_t) load(addr, 1);         info.is_mem = true; info.mem_addr = addr; break;
    case Op::LHU: reg[d.rd] = (uint16_t)load(addr, 2);         info.is_mem = true; info.mem_addr = addr; break;

    // ---- ALU immediate (0010011) ----
    case Op::ADDI:  reg[d.rd] = a + d.imm;                              break;
    case Op::SLLI:  reg[d.rd] = a << d.imm;                             break;   // imm = shamt (0-31)
    case Op::SLTI:  reg[d.rd] = (int32_t)a < d.imm;                     break;
    case Op::SLTIU: reg[d.rd] = a < (uint32_t)d.imm;                    break;
    case Op::XORI:  reg[d.rd] = a ^ d.imm;                              break;
    case Op::SRLI:  reg[d.rd] = a >> d.imm;                             break;
    case Op::SRAI:  reg[d.rd] = (uint32_t)((int32_t)a >> d.imm);        break;
    case Op::ORI:   reg[d.rd] = a | d.imm;                              break;
    case Op::ANDI:  reg[d.rd] = a & d.imm;                              break;

    // ---- U-type (imm already = upimm << 12) ----
    case Op::AUIPC: reg[d.rd] = pc + d.imm;                             break;

    // ---- stores (0100011) ----
    case Op::SB: store(addr, b, 1); info.is_mem = info.is_store = true; info.mem_addr = addr; break;
    case Op::SH: store(addr, b, 2); info.is_mem = info.is_store = true; info.mem_addr = addr; break;
    case Op::SW: store(addr, b, 4); info.is_mem = info.is_store = true; info.mem_addr = addr; break;

    // ---- ALU register (0110011) ----
    case Op::ADD:  reg[d.rd] = a + b;                                   break;
    case Op::SUB:  reg[d.rd] = a - b;                                   break;
    case Op::SLL:  reg[d.rd] = a << (b & 31);                           break;
    case Op::SLT:  reg[d.rd] = (int32_t)a < (int32_t)b;                 break;
    case Op::SLTU: reg[d.rd] = a < b;                                   break;
    case Op::XOR:  reg[d.rd] = a ^ b;                                   break;
    case Op::SRL:  reg[d.rd] = a >> (b & 31);                           break;
    case Op::SRA:  reg[d.rd] = (uint32_t)((int32_t)a >> (b & 31));      break;
    case Op::OR:   reg[d.rd] = a | b;                                   break;
    case Op::AND:  reg[d.rd] = a & b;                                   break;

    case Op::LUI:  reg[d.rd] = d.imm;                                   break;

    // ---- branches (1100011): target = pc + imm ----
    case Op::BEQ:  info.taken = (a == b);                   break;
    case Op::BNE:  info.taken = (a != b);                   break;
    case Op::BLT:  info.taken = ((int32_t)a <  (int32_t)b); break;
    case Op::BGE:  info.taken = ((int32_t)a >= (int32_t)b); break;
    case Op::BLTU: info.taken = (a <  b);                   break;
    case Op::BGEU: info.taken = (a >= b);                   break;

    // ---- jumps: target computed from a (read before rd is written; rd may equal rs1) ----
    case Op::JALR: next_pc = (a + d.imm) & ~1u; reg[d.rd] = pc + 4; break;
    case Op::JAL:  next_pc = pc + d.imm;        reg[d.rd] = pc + 4; break;

    // ---- RV32F subset ----
    case Op::FADD:  freg[d.rd] = fpu_fadd(fa, fb);  break;
    case Op::FSUB:  freg[d.rd] = fpu_fsub(fa, fb);  break;
    case Op::FMUL:  freg[d.rd] = fpu_fmul(fa, fb);  break;
    case Op::FDIV:  freg[d.rd] = fpu_fdiv(fa, fb);  break;
    case Op::FSQRT: freg[d.rd] = fpu_fsqrt(fa);     break;
    case Op::FSGNJ:  freg[d.rd] = fpu_fsgnj(fa, fb); break;
    case Op::FSGNJN: freg[d.rd] = fpu_fsgnjn(fa, fb); break;
    case Op::FSGNJX: freg[d.rd] = fpu_fsgnjx(fa, fb); break;
    case Op::FMIN:  freg[d.rd] = fpu_fmin(fa, fb);  break;
    case Op::FMAX:  freg[d.rd] = fpu_fmax(fa, fb);  break;
    case Op::FEQ:   reg[d.rd]  = fpu_feq(fa, fb);   break;   // result → integer reg
    case Op::FLT:   reg[d.rd]  = fpu_flt(fa, fb);   break;
    case Op::FLE:   reg[d.rd]  = fpu_fle(fa, fb);   break;

    case Op::FLW: freg[d.rd] = load(addr, 4);  info.is_mem = true; info.mem_addr = addr; break;
    case Op::FSW: store(addr, fb, 4);          info.is_mem = info.is_store = true; info.mem_addr = addr; break;

    case Op::FCVT_W_S: reg[d.rd]  = (uint32_t)fpu_ftoi(fa);  break;   // float → int (value)
    case Op::FCVT_S_W: freg[d.rd] = fpu_itof((int32_t)a);    break;   // int → float (value)
    case Op::FMV_X_W:  reg[d.rd]  = fa;                      break;   // copy bits, no conversion
    case Op::FMV_W_X:  freg[d.rd] = a;                       break;

    // ---- system ----
    case Op::FENCE:  break;                                           // no-op
    case Op::ECALL:  halted = true; break;                            // TODO: team-defined I/O / exit
    case Op::EBREAK: halted = true; break;

    case Op::INVALID:
    default:
        fault("invalid instruction at pc=0x%08x (word 0x%08x)\n", pc, imem[pc >> 2]);
        break;
    }

    if (info.taken)
        next_pc = pc + d.imm;       // branch target

    reg[0] = 0;                     // x0 is hardwired to 0

    // stack/heap check: stack grows down from sp, heap grows up from hp; sp below hp = overlap.
    // skipped while sp is 0: start code may set hp (gp) before sp.
    if (reg[SP] && reg[SP] < reg[HP]) {
        fault("stack and heap overlap: sp=0x%08x hp=0x%08x pc=0x%08x\n", reg[SP], reg[HP], pc);
    }
    info.next_pc = next_pc;         // real next pc, checked against branch prediction

    bool jump = d.op == Op::JAL || d.op == Op::JALR || info.taken;
    if (jump && !jump_ok(next_pc)) return info;     // halt, pc stays at the jump
    if (abnormal && halted) return info;           // fault: pc stays at the faulting instr (a board-fail warning sets only abnormal)
    pc = next_pc;
    return info;
}
