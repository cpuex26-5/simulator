#include "timing.hpp"
#include <algorithm>
#include <cstdio>
#include "mmio.hpp"

void Timing::account(const Decoded& d, const ExecInfo& info) {

    // 0. stats: per-instr count
    instr_cnt[(int)d.op]++;

    // 1. IF
    b[IF] = std::max(cycle, pb[ID]);
    e[IF] = b[IF] + cfg.lat_IF;

    // 2. ID
    b[ID] = std::max(e[IF], pb[EX]);
    e[ID] = b[ID] + cfg.lat_ID;

    // 3. EX, start when operands are ready
    const bool load_fwd = cfg.forward && cfg.load_forward;   // load value from MEM; off = from WB only, store waits for its data in EX too
    uint64_t ok = 0;
    switch (d.op) {
    case Op::LB:
    case Op::LH:
    case Op::LW:
    case Op::LBU:
    case Op::LHU:       ok = ready[d.rs1];  break;   // x <- x

    case Op::ADDI:
    case Op::SLLI:
    case Op::SLTI:
    case Op::SLTIU:
    case Op::XORI:
    case Op::SRLI:
    case Op::SRAI:
    case Op::ORI:
    case Op::ANDI:      ok = ready[d.rs1];  break;   // x <- x

    case Op::AUIPC:     break;      // no source

    case Op::SB:
    case Op::SH:
    case Op::SW:        ok = load_fwd ? ready[d.rs1] : std::max(ready[d.rs1], ready[d.rs2]);  break;   // base, data (store uses only base in EX, load->store with same rs2 can forwarding MEM->MEM)

    case Op::ADD:
    case Op::SUB:
    case Op::SLL:
    case Op::SLT:
    case Op::SLTU:
    case Op::XOR:
    case Op::SRL:
    case Op::SRA:
    case Op::OR:
    case Op::AND:       ok = std::max(ready[d.rs1], ready[d.rs2]);  break;   // x <- x, x

    case Op::LUI:       break;      // no source

    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU:      ok = std::max(ready[d.rs1], ready[d.rs2]);  break;   // compare x, x

    case Op::JALR:      ok = ready[d.rs1];  break;   // target base

    case Op::JAL:       break;      // no source

    case Op::FADD:
    case Op::FSUB:
    case Op::FMUL:
    case Op::FDIV:
    case Op::FMIN:
    case Op::FMAX:
    case Op::FEQ:
    case Op::FLT:
    case Op::FLE:       ok = std::max(fready[d.rs1], fready[d.rs2]);  break;   // f, f
    case Op::FSQRT:     ok = fready[d.rs1];  break;  // f
    case Op::FSGNJ:
    case Op::FSGNJN:
    case Op::FSGNJX:    ok = std::max(fready[d.rs1], fready[d.rs2]);  break;   // f, f

    case Op::FLW:       ok = ready[d.rs1];  break;   // x base

    case Op::FSW:       ok = load_fwd ? ready[d.rs1] : std::max(ready[d.rs1], fready[d.rs2]);  break;   // base, data (store uses only base in EX, load->store with same rs2 can forwarding MEM->MEM)

    case Op::FCVT_W_S:
    case Op::FMV_X_W:   ok = fready[d.rs1];  break;  // f source
    case Op::FCVT_S_W:
    case Op::FMV_W_X:   ok = ready[d.rs1];  break;   // x source
    }
    b[EX] = std::max({e[ID], pb[MEM], ok});

    // EX, latency
    uint64_t lat=0;
    switch (d.op) { // fpu, etc.
    case Op::LB:
    case Op::LH:
    case Op::LW:
    case Op::LBU:
    case Op::LHU:

    case Op::ADDI:
    case Op::SLLI:
    case Op::SLTI:
    case Op::SLTIU:
    case Op::XORI:
    case Op::SRLI:
    case Op::SRAI:
    case Op::ORI:
    case Op::ANDI:

    case Op::AUIPC:

    case Op::SB:
    case Op::SH:
    case Op::SW:

    case Op::ADD:
    case Op::SUB:
    case Op::SLL:
    case Op::SLT:
    case Op::SLTU:
    case Op::XOR:
    case Op::SRL:
    case Op::SRA:
    case Op::OR:
    case Op::AND:

    case Op::LUI:

    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU:

    case Op::JALR:

    case Op::JAL:       lat = cfg.lat_alu;  break;      // all int instr use same lat_alu

    case Op::FADD:
    case Op::FSUB:      lat = cfg.lat_fadd;  break;
    case Op::FMUL:      lat = cfg.lat_fmul;  break;
    case Op::FDIV:      lat = cfg.lat_fdiv;  break;
    case Op::FSQRT:     lat = cfg.lat_fsqrt;  break;
    case Op::FSGNJ:
    case Op::FSGNJN:
    case Op::FSGNJX:    lat = cfg.lat_fsgnj;  break;
    case Op::FMIN:
    case Op::FMAX:
    case Op::FEQ:
    case Op::FLT:
    case Op::FLE:       lat = cfg.lat_fcmp;  break;

    case Op::FLW:       lat = cfg.lat_alu;  break;      // load fpu

    case Op::FSW:       lat = cfg.lat_alu;  break;      // store fpu

    case Op::FCVT_W_S:
    case Op::FCVT_S_W:  lat = cfg.lat_fcvt;  break;
    case Op::FMV_X_W:
    case Op::FMV_W_X:   lat = cfg.lat_fmv;  break;
    }
    e[EX] = b[EX] + lat;
    
    // 4. MEM   
    if (Op::SB <= d.op && d.op <= Op::SW) b[MEM] = std::max({e[EX], pb[WB], ready[d.rs2]});   // load->store with same rs2 can forwarding MEM->MEM (int)
    else if (d.op == Op::FSW) b[MEM] = std::max({e[EX], pb[WB], fready[d.rs2]});              // load->store with same rs2 can forwarding MEM->MEM (fpu)
    else b[MEM] = std::max(e[EX], pb[WB]);
    if (info.is_mem) {
        if (info.mem_addr == UART_TX_DATA && Op::SB <= d.op && d.op <= Op::SW) {   // TX store: into the TX FIFO, stalls only when full
            uint64_t t = b[MEM];
            while (!tx_start.empty() && tx_start.front() <= t) tx_start.pop_front();   // those bytes already left the FIFO
            if (tx_start.size() >= cfg.uart_fifo) { t = tx_start.front(); tx_start.pop_front(); }   // full: wait until one leaves
            e[MEM] = t + cfg.lat_mmio;
            uint64_t start = std::max(e[MEM], tx_done);
            tx_start.push_back(start);
            tx_done = start + cfg.uart_byte_cycles;
            if (!aa_seen && uart_aa_sent()) { aa_seen = true; aa_done = tx_done; }   // functional ran first: this store was the 0xaa
        }
        else if (info.mem_addr == UART_RX_DATA && Op::LB <= d.op && d.op <= Op::LHU && uart_rx_size()) {   // (no input: plain MMIO below)   // RX load: blocks until the byte has arrived
            uint64_t arrive = aa_done + cfg.server_delay + (rx_k + 1) * cfg.uart_byte_cycles;   // server sends back to back
            e[MEM] = std::max(b[MEM], arrive) + cfg.lat_mmio;
            if (!overrun_warned && rx_k + cfg.uart_fifo < uart_rx_size()
                && aa_done + cfg.server_delay + (rx_k + 1 + cfg.uart_fifo) * cfg.uart_byte_cycles <= b[MEM]) {
                fprintf(stderr, "uart: RX FIFO overrun at input byte %llu (cycle %llu): board would lose input\n",
                        (unsigned long long)rx_k, (unsigned long long)b[MEM]);
                overrun_warned = true;
                abnormal = true;            // board fails: input lost, exit status 2 (run goes on)
            }
            rx_k++;
        }
        else if (info.mem_addr >= 0xffff0000)   // MMIO 
            e[MEM] = b[MEM] + cfg.lat_mmio;
        else if (!cache.access(info.mem_addr))  // cache miss
            e[MEM] = b[MEM] + cfg.lat_mem + cfg.miss_penalty;
        else e[MEM] = b[MEM] + cfg.lat_mem;     // cache hit
    }
    else e[MEM] = b[MEM] + 1;       // not MEM, just pass through

    // 5. WB
    b[WB] = e[MEM];
    e[WB] = b[WB] + cfg.lat_WB;

    // Result ready: destination register usable from 
    // if forward: e[EX] when not load / e[MEM] when load (e[WB] if load_forward 0)
    // else: e[WB]
    switch (d.op) {
        case Op::LB:
        case Op::LH:
        case Op::LW:
        case Op::LBU:
        case Op::LHU:       ready[d.rd] = std::max(ready[d.rd], load_fwd ? e[MEM] : e[WB]);  break;  // load ready after MEM (WB if load_forward 0)

        case Op::ADDI:
        case Op::SLLI:
        case Op::SLTI:
        case Op::SLTIU:
        case Op::XORI:
        case Op::SRLI:
        case Op::SRAI:
        case Op::ORI:
        case Op::ANDI:

        case Op::AUIPC:     ready[d.rd] = std::max(ready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;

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
        case Op::AND:

        case Op::LUI:       ready[d.rd] = std::max(ready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;

        case Op::BEQ:
        case Op::BNE:
        case Op::BLT:
        case Op::BGE:
        case Op::BLTU:
        case Op::BGEU:      break;   // no write

        case Op::JALR:      ready[d.rd] = std::max(ready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;   // link pc + 4

        case Op::JAL:       ready[d.rd] = std::max(ready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;   // link pc + 4

        case Op::FADD:
        case Op::FSUB:
        case Op::FMUL:
        case Op::FDIV:
        case Op::FSQRT:
        case Op::FSGNJ:
        case Op::FSGNJN:
        case Op::FSGNJX:
        case Op::FMIN:
        case Op::FMAX:      fready[d.rd] = std::max(fready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;
        case Op::FEQ:
        case Op::FLT:
        case Op::FLE:       ready[d.rd] = std::max(ready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;   // compare result -> x reg

        case Op::FLW:       fready[d.rd] = std::max(fready[d.rd], load_fwd ? e[MEM] : e[WB]);  break;    // load ready after MEM (WB if load_forward 0)

        case Op::FSW:       break;   // no write

        case Op::FCVT_W_S:
        case Op::FMV_X_W:   ready[d.rd] = std::max(ready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;   // -> x reg
        case Op::FCVT_S_W:
        case Op::FMV_W_X:   fready[d.rd] = std::max(fready[d.rd], cfg.forward ? e[EX] : e[WB]);  break;  // -> f reg
    }
    ready[0] = 0;   // x0 always ready (f0 is a normal register)

    // Next instr cycle, branch penalty
    BrKind kind = branch.classify(d);
    if (kind == BrKind::NONE) cycle = b[IF] + 1;                    // no branch
    else {
        Prediction p = branch.predict(info.pc, b[IF]);              // at own IF: sees learning visible by b[IF]
        branch.resolve(d, kind, p, info.pc, info.next_pc, info.taken, e[EX]);   // learning visible from e[EX]
        bool hit = branch.enable && kind != BrKind::JALR && p.next_pc == info.next_pc;
        cycle = hit ? b[IF] + 1 : e[EX];                            // right: 0 bubbles; wrong: redirect at EX (IF, ID flushed)
    }

    for (int i=0; i<5; i++) pb[i] = b[i], pe[i] = e[i]; 
}

/* TODO: pipeline FPU
use unit_ready[{IF, ID, ALU, FPU, MEM, WB}] instead of pb[s+1]
In this case, we can have ALU and FPU units separated.
*/

// TODO: combine 3 switch-case tables ?