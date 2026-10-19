#include "timing.hpp"
#include <algorithm>

void Timing::account(const Decoded& d, const ExecInfo& info) {
    /*
    Currently, no fpu pipeline
    */

    uint64_t start = cycle;

    // 1. Operand-ready check.
    switch (d.op) {
        case Op::LB:
        case Op::LH:
        case Op::LW:
        case Op::LBU:
        case Op::LHU:       start = std::max(cycle, ready[d.rs1]);  break;   // x <- x

        case Op::ADDI:
        case Op::SLLI:
        case Op::SLTI:
        case Op::SLTIU:
        case Op::XORI:
        case Op::SRLI:
        case Op::SRAI:
        case Op::ORI:
        case Op::ANDI:      start = std::max(cycle, ready[d.rs1]);  break;   // x <- x

        case Op::AUIPC:     start = cycle;  break;                           // no source

        case Op::SB:
        case Op::SH:
        case Op::SW:        start = std::max({cycle, ready[d.rs1], ready[d.rs2]});  break;   // base, data

        case Op::ADD:
        case Op::SUB:
        case Op::SLL:
        case Op::SLT:
        case Op::SLTU:
        case Op::XOR:
        case Op::SRL:
        case Op::SRA:
        case Op::OR:
        case Op::AND:       start = std::max({cycle, ready[d.rs1], ready[d.rs2]});  break;   // x <- x, x

        case Op::LUI:       start = cycle;  break;                           // no source

        case Op::BEQ:
        case Op::BNE:
        case Op::BLT:
        case Op::BGE:
        case Op::BLTU:
        case Op::BGEU:      start = std::max({cycle, ready[d.rs1], ready[d.rs2]});  break;   // compare x, x

        case Op::JALR:      start = std::max(cycle, ready[d.rs1]);  break;   // target base

        case Op::JAL:       start = cycle;  break;                           // no source

        case Op::FADD:
        case Op::FSUB:
        case Op::FMUL:
        case Op::FDIV:
        case Op::FMIN:
        case Op::FMAX:
        case Op::FEQ:
        case Op::FLT:
        case Op::FLE:       start = std::max({cycle, fready[d.rs1], fready[d.rs2]});  break;   // f, f
        case Op::FSQRT:     start = std::max(cycle, fready[d.rs1]);  break;  // f

        case Op::FLW:       start = std::max(cycle, ready[d.rs1]);  break;   // x base

        case Op::FSW:       start = std::max({cycle, ready[d.rs1], fready[d.rs2]});  break;  // x base, f data

        case Op::FCVT_W_S:
        case Op::FMV_X_W:   start = std::max(cycle, fready[d.rs1]);  break;  // f source
        case Op::FCVT_S_W:
        case Op::FMV_W_X:   start = std::max(cycle, ready[d.rs1]);  break;   // x source
    }

    // 2. Latency.
    uint64_t lat=0;
    switch (d.op) { // fpu, etc.
        case Op::LB:
        case Op::LH:
        case Op::LW:
        case Op::LBU:
        case Op::LHU:       lat = cfg.lat_load;  break;

        case Op::ADDI:
        case Op::SLLI:
        case Op::SLTI:
        case Op::SLTIU:
        case Op::XORI:
        case Op::SRLI:
        case Op::SRAI:
        case Op::ORI:
        case Op::ANDI:      lat = cfg.lat_alu;  break;

        case Op::AUIPC:     lat = cfg.lat_alu;  break;

        case Op::SB:
        case Op::SH:
        case Op::SW:        lat = cfg.lat_store;  break;

        case Op::ADD:
        case Op::SUB:
        case Op::SLL:
        case Op::SLT:
        case Op::SLTU:
        case Op::XOR:
        case Op::SRL:
        case Op::SRA:
        case Op::OR:
        case Op::AND:       lat = cfg.lat_alu;  break;

        case Op::LUI:       lat = cfg.lat_alu;  break;

        case Op::BEQ:
        case Op::BNE:
        case Op::BLT:
        case Op::BGE:
        case Op::BLTU:
        case Op::BGEU:      lat = cfg.lat_alu;  break;   // + branch_penalty below if taken

        case Op::JALR:      lat = cfg.lat_alu;  break;   // taken = true in execute()

        case Op::JAL:       lat = cfg.lat_alu;  break;

        case Op::FADD:
        case Op::FSUB:      lat = cfg.lat_fadd;  break;
        case Op::FMUL:      lat = cfg.lat_fmul;  break;
        case Op::FDIV:      lat = cfg.lat_fdiv;  break;
        case Op::FSQRT:     lat = cfg.lat_fsqrt;  break;
        case Op::FMIN:
        case Op::FMAX:
        case Op::FEQ:
        case Op::FLT:
        case Op::FLE:       lat = cfg.lat_fcmp;  break;

        case Op::FLW:       lat = cfg.lat_load;  break;

        case Op::FSW:       lat = cfg.lat_store;  break;

        case Op::FCVT_W_S:
        case Op::FCVT_S_W:  lat = cfg.lat_fcvt;  break;
        case Op::FMV_X_W:
        case Op::FMV_W_X:   lat = cfg.lat_fmv;  break;
    }
    
    // 3. Cache lookup if is_mem, adding the miss penalty.
    if (info.is_mem && !cache.access(info.mem_addr)) lat += cfg.miss_penalty;

    // Result ready: destination register usable from start + lat
    switch (d.op) {
        case Op::LB:
        case Op::LH:
        case Op::LW:
        case Op::LBU:
        case Op::LHU:       ready[d.rd] = start + lat;  break;

        case Op::ADDI:
        case Op::SLLI:
        case Op::SLTI:
        case Op::SLTIU:
        case Op::XORI:
        case Op::SRLI:
        case Op::SRAI:
        case Op::ORI:
        case Op::ANDI:      ready[d.rd] = start + lat;  break;

        case Op::AUIPC:     ready[d.rd] = start + lat;  break;

        case Op::SB:
        case Op::SH:
        case Op::SW:        break;   // no write

        case Op::ADD:
        case Op::SUB:
        case Op::SLL:
        case Op::SLT:
        case Op::SLTU:
        case Op::XOR:
        case Op::SRL:
        case Op::SRA:
        case Op::OR:
        case Op::AND:       ready[d.rd] = start + lat;  break;

        case Op::LUI:       ready[d.rd] = start + lat;  break;

        case Op::BEQ:
        case Op::BNE:
        case Op::BLT:
        case Op::BGE:
        case Op::BLTU:
        case Op::BGEU:      break;   // no write

        case Op::JALR:      ready[d.rd] = start + lat;  break;   // link pc + 4

        case Op::JAL:       ready[d.rd] = start + lat;  break;   // link pc + 4

        case Op::FADD:
        case Op::FSUB:
        case Op::FMUL:
        case Op::FDIV:
        case Op::FSQRT:
        case Op::FMIN:
        case Op::FMAX:      fready[d.rd] = start + lat;  break;
        case Op::FEQ:
        case Op::FLT:
        case Op::FLE:       ready[d.rd] = start + lat;  break;   // compare result -> x reg

        case Op::FLW:       fready[d.rd] = start + lat;  break;

        case Op::FSW:       break;   // no write

        case Op::FCVT_W_S:
        case Op::FMV_X_W:   ready[d.rd] = start + lat;  break;   // -> x reg
        case Op::FCVT_S_W:
        case Op::FMV_W_X:   fready[d.rd] = start + lat;  break;  // -> f reg
    }
    ready[0] = 0;   // x0 always ready (f0 is a normal register)

    // 4. Branch penalty if taken.
    if (info.taken) cycle += cfg.branch_penalty;
    cycle++;
}