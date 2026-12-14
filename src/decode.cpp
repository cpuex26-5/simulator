#include "decode.hpp"

enum : uint32_t {
    OPC_LOAD     = 0b0000011,   //   3  I  lb lh lw lbu lhu
    OPC_LOAD_FP  = 0b0000111,   //   7  I  flw
    OPC_FLUI     = 0b0001011,   //  11  U  flui
    OPC_MISC_MEM = 0b0001111,   //  15  I  fence
    OPC_OP_IMM   = 0b0010011,   //  19  I  addi slli slti sltiu xori srli srai ori andi
    OPC_AUIPC    = 0b0010111,   //  23  U  auipc
    OPC_STORE    = 0b0100011,   //  35  S  sb sh sw
    OPC_STORE_FP = 0b0100111,   //  39  S  fsw
    OPC_FLHI     = 0b0101011,   //  43  I  flhi
    OPC_OP       = 0b0110011,   //  51  R  add sub sll slt sltu xor srl sra or and
    OPC_LUI      = 0b0110111,   //  55  U  lui
    OPC_OP_FP    = 0b1010011,   //  83  R  fadd fsub fmul fdiv fsqrt floor fmin fmax feq flt fle fcvt fmv
    OPC_BRANCH   = 0b1100011,   //  99  B  beq bne blt bge bltu bgeu
    OPC_JALR     = 0b1100111,   // 103  I  jalr
    OPC_JAL      = 0b1101111,   // 111  J  jal
    OPC_SYSTEM   = 0b1110011,   // 115  I  ecall ebreak
    OPC_FBRANCH  = 0b1111011,   // 123  B  fbeq fbne fblt fbge
};

enum class Fmt : uint8_t { R, I, S, B, U, J, INVALID };

// opcode → instruction format
constexpr Fmt opc_fmt(uint32_t opc) {
    switch (opc) {
        case OPC_LOAD:     return Fmt::I;   //   3  lb lh lw lbu lhu
        case OPC_LOAD_FP:  return Fmt::I;   //   7  flw
        case OPC_FLUI:     return Fmt::U;   //  11  flui
        case OPC_MISC_MEM: return Fmt::I;   //  15  fence
        case OPC_OP_IMM:   return Fmt::I;   //  19  addi slli slti sltiu xori srli srai ori andi
        case OPC_AUIPC:    return Fmt::U;   //  23  auipc
        case OPC_STORE:    return Fmt::S;   //  35  sb sh sw
        case OPC_STORE_FP: return Fmt::S;   //  39  fsw
        case OPC_FLHI:     return Fmt::I;   //  43  flhi
        case OPC_OP:       return Fmt::R;   //  51  add sub sll slt sltu xor srl sra or and
        case OPC_LUI:      return Fmt::U;   //  55  lui
        case OPC_OP_FP:    return Fmt::R;   //  83  fadd fsub fmul fdiv fsqrt floor fmin fmax feq flt fle fcvt fmv
        case OPC_BRANCH:   return Fmt::B;   //  99  beq bne blt bge bltu bgeu
        case OPC_JALR:     return Fmt::I;   // 103  jalr
        case OPC_JAL:      return Fmt::J;   // 111  jal
        case OPC_SYSTEM:   return Fmt::I;   // 115  ecall ebreak
        case OPC_FBRANCH:  return Fmt::B;   // 123  fbeq fbne fblt fbge
        default:           return Fmt::INVALID;
    }
}

int32_t imm_B(uint32_t i) {
    uint32_t x = ((i >> 31) & 0x1)  << 12
               | ((i >>  7) & 0x1)  << 11
               | ((i >> 25) & 0x3f) << 5
               | ((i >>  8) & 0xf)  << 1;
    return (int32_t)(x << 19) >> 19;      // sign-extend from bit 12
}

int32_t imm_J(uint32_t i) {
    uint32_t x = ((i >> 31) & 0x1)   << 20
               | ((i >> 12) & 0xff)  << 12
               | ((i >> 20) & 0x1)   << 11
               | ((i >> 21) & 0x3ff) << 1;
    return (int32_t)(x << 11) >> 11;      // sign-extend from bit 20
}

Decoded decode(uint32_t instr) {
    uint32_t opc = instr & 0x7f;                // 6:0
    uint32_t rd = (instr >> 7) & 0x1f;          // 11:7
    uint32_t funct3 = (instr >> 12) & 0x7;      // 14:12
    uint32_t rs1 = (instr >> 15) & 0x1f;        // 19:15
    uint32_t rs2 = (instr >> 20) & 0x1f;        // 24:20
    uint32_t funct7 = (instr >> 25);            // 31:25

    int32_t imm = 0;    // signed int
    switch (opc_fmt(opc)) {
        case Fmt::I:    imm = (int32_t)instr >> 20; break;
        case Fmt::S:    imm = ((int32_t)instr >> 25) << 5 | rd; break;
        case Fmt::B:    imm = imm_B(instr); break;
        case Fmt::U:    imm = instr & 0xfffff000; break;
        case Fmt::J:    imm = imm_J(instr); break;
        default:   break; //error
    }

    Decoded d{};
    d.instr = instr;
    d.op  = Op::INVALID;        // stays INVALID unless a case below matches
    d.rd  = rd;
    d.rs1 = rs1;
    d.rs2 = rs2;
    d.imm = imm;

    switch (opc) {
    // ---- Table B.1 RV32I ----
    case OPC_LOAD:                                  // 0000011 (3)
        switch (funct3) {
            case 0b010: d.op = Op::LW;  break;
        }
        break;

    case OPC_OP_IMM:                                // 0010011 (19)
        switch (funct3) {
            case 0b000: d.op = Op::ADDI; break;
            case 0b001: if (funct7 == 0x00) { d.op = Op::SLLI; d.imm = rs2; } break;   // imm = shamt
            case 0b010: d.op = Op::SLTI;  break;
            case 0b011: d.op = Op::SLTIU; break;
            case 0b100: d.op = Op::XORI;  break;
            case 0b101: if      (funct7 == 0x00) { d.op = Op::SRLI; d.imm = rs2; }     // imm = shamt
                        else if (funct7 == 0x20) { d.op = Op::SRAI; d.imm = rs2; }
                        break;
            case 0b110: d.op = Op::ORI;  break;
            case 0b111: d.op = Op::ANDI; break;
        }
        break;

    case OPC_AUIPC:                                 // 0010111 (23)
        d.op = Op::AUIPC;
        break;

    case OPC_STORE:                                 // 0100011 (35)
        switch (funct3) {
            case 0b010: d.op = Op::SW; break;
        }
        break;

    case OPC_OP:                                    // 0110011 (51)
        if (funct7 == 0x00) {
            switch (funct3) {
                case 0b000: d.op = Op::ADD;  break;
                case 0b001: d.op = Op::SLL;  break;
                case 0b010: d.op = Op::SLT;  break;
                case 0b011: d.op = Op::SLTU; break;
                case 0b100: d.op = Op::XOR;  break;
                case 0b101: d.op = Op::SRL;  break;
                case 0b110: d.op = Op::OR;   break;
                case 0b111: d.op = Op::AND;  break;
            }
        } else if (funct7 == 0x20) {
            switch (funct3) {
                case 0b000: d.op = Op::SUB; break;
                case 0b101: d.op = Op::SRA; break;
            }
        }
        break;

    case OPC_LUI:                                   // 0110111 (55)
        d.op = Op::LUI;
        break;

    case OPC_BRANCH:                                // 1100011 (99)
        switch (funct3) {
            case 0b000: d.op = Op::BEQ;  break;
            case 0b001: d.op = Op::BNE;  break;
            case 0b100: d.op = Op::BLT;  break;
            case 0b101: d.op = Op::BGE;  break;
            case 0b110: d.op = Op::BLTU; break;
            case 0b111: d.op = Op::BGEU; break;
        }
        break;

    case OPC_JALR:                                  // 1100111 (103)
        if (funct3 == 0b000) d.op = Op::JALR;
        break;

    case OPC_JAL:                                   // 1101111 (111)
        d.op = Op::JAL;
        break;

    // ---- Table B.3 RVF subset (team-adopted) ----
    // funct7 = funct5 + fmt(00 = single); funct3 = rm (rounding) on arithmetic/cvt → ignored
    case OPC_OP_FP:                                 // 1010011 (83)
        switch (funct7) {
            case 0b0000000: d.op = Op::FADD; break;
            case 0b0000100: d.op = Op::FSUB; break;
            case 0b0001000: d.op = Op::FMUL; break;
            case 0b0001100: d.op = Op::FDIV; break;
            case 0b0101100: if (rs2 == 0) d.op = Op::FSQRT; break;
            case 0b0100000: if (rs2 == 0 && funct3 == 0b000) d.op = Op::FLOOR; break;
            case 0b0010000:
                if      (funct3 == 0b000) d.op = Op::FSGNJ;
                else if (funct3 == 0b001) d.op = Op::FSGNJN;
                else if (funct3 == 0b010) d.op = Op::FSGNJX;
                break;
            case 0b0010100:
                if      (funct3 == 0b000) d.op = Op::FMIN;
                else if (funct3 == 0b001) d.op = Op::FMAX;
                break;
            case 0b1010000:
                if      (funct3 == 0b010) d.op = Op::FEQ;
                else if (funct3 == 0b001) d.op = Op::FLT;
                else if (funct3 == 0b000) d.op = Op::FLE;
                break;
            case 0b1100000: if (rs2 == 0) d.op = Op::FCVT_W_S; break;   // rs2 = 00001 (.wu) not adopted
            case 0b1101000: if (rs2 == 0) d.op = Op::FCVT_S_W; break;
            case 0b1110000: if (rs2 == 0 && funct3 == 0b000) d.op = Op::FMV_X_W; break;
            case 0b1111000: if (rs2 == 0 && funct3 == 0b000) d.op = Op::FMV_W_X; break;
        }
        break;

    case OPC_LOAD_FP:                               // 0000111 (7)
        if (funct3 == 0b010) d.op = Op::FLW;
        break;

    case OPC_STORE_FP:                              // 0100111 (39)
        if (funct3 == 0b010) d.op = Op::FSW;
        break;

    // ---- team instructions (isa v0.2.0) ----
    case OPC_FBRANCH:                               // 1111011 (123)
        switch (funct3) {
            case 0b000: d.op = Op::FBEQ; break;
            case 0b001: d.op = Op::FBNE; break;
            case 0b100: d.op = Op::FBLT; break;
            case 0b101: d.op = Op::FBGE; break;
        }
        break;

    case OPC_FLUI:                                  // 0001011 (11)
        d.op = Op::FLUI;
        break;

    case OPC_FLHI:                                  // 0101011 (43)
        if (funct3 == 0b000) { d.op = Op::FLHI; d.imm = instr >> 20; }     // zero-extended
        break;

    // ---- not in tables: system ----
    case OPC_MISC_MEM:                              // 0001111 (15)
        if (funct3 == 0b000) d.op = Op::FENCE;
        break;

    case OPC_SYSTEM:                                // 1110011 (115)
        if      (instr == 0x00000073) d.op = Op::ECALL;
        else if (instr == 0x00100073) d.op = Op::EBREAK;
        break;
    }
    
    return d;
}