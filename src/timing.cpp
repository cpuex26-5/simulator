#include "timing.hpp"
#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include "mmio.hpp"

// clk from an FPU result to its first user: the user reads it in ID in the clock it comes out, enters EX one later (Core pipeline_core.sv id_wait_fp)
#define FPU_RESULT_CLK 1

// one row per op: sources, destination, EX latency
Timing::Timing(const char *config) : cfg(config) {
    const bool load_fwd = cfg.forward && cfg.load_forward;   // load value from MEM; off = from WB only
    const Stage alu = cfg.forward ? EX : WB, load = load_fwd ? MEM : WB;
    auto set = [&](std::initializer_list<Op> ops, OpTiming t) { for (Op op : ops) op_timing[(int)op] = t; };
    auto store = [&](RegFile data) { return OpTiming{X, cfg.forward ? NO_SRC : data, data, NO_DST, EX, cfg.lat_alu}; };   // store data: needed at MEM (forwarded), no forwarding = in EX

    //                                                                   ex1     ex2     mem2    dst     done  lat
    set({Op::LW},                                                       {X,      NO_SRC, NO_SRC, X,      load, cfg.lat_alu});
    set({Op::FLW},                                                      {X,      NO_SRC, NO_SRC, F,      load, cfg.lat_alu});
    set({Op::SW},                                                       store(X));
    set({Op::FSW},                                                      store(F));
    set({Op::ADDI, Op::SLLI, Op::SLTI, Op::SLTIU, Op::XORI, Op::SRLI, Op::SRAI, Op::ORI, Op::ANDI, Op::JALR},
                                                                        {X,      NO_SRC, NO_SRC, X,      alu,  cfg.lat_alu});
    set({Op::ADD, Op::SUB, Op::SLL, Op::SLT, Op::SLTU, Op::XOR, Op::SRL, Op::SRA, Op::OR, Op::AND},
                                                                        {X,      X,      NO_SRC, X,      alu,  cfg.lat_alu});
    set({Op::LUI, Op::AUIPC, Op::JAL},                                  {NO_SRC, NO_SRC, NO_SRC, X,      alu,  cfg.lat_alu});
    set({Op::BEQ, Op::BNE, Op::BLT, Op::BGE, Op::BLTU, Op::BGEU},       {X,      X,      NO_SRC, NO_DST, EX,   cfg.lat_alu});
    set({Op::FADD, Op::FSUB},                                           {F,      F,      NO_SRC, F,      alu,  cfg.lat_fadd});
    set({Op::FMUL},                                                     {F,      F,      NO_SRC, F,      alu,  cfg.lat_fmul});
    set({Op::FDIV},                                                     {F,      F,      NO_SRC, F,      alu,  cfg.lat_fdiv});
    set({Op::FSQRT},                                                    {F,      NO_SRC, NO_SRC, F,      alu,  cfg.lat_fsqrt});
    set({Op::FSGNJ, Op::FSGNJN, Op::FSGNJX},                            {F,      F,      NO_SRC, F,      alu,  cfg.lat_fsgnj});
    set({Op::FMIN, Op::FMAX},                                           {F,      F,      NO_SRC, F,      alu,  cfg.lat_fcmp});
    set({Op::FEQ, Op::FLT, Op::FLE},                                    {F,      F,      NO_SRC, X,      alu,  cfg.lat_fcmp});
    set({Op::FCVT_W_S},                                                 {F,      NO_SRC, NO_SRC, X,      alu,  cfg.lat_fcvt});
    set({Op::FCVT_S_W},                                                 {X,      NO_SRC, NO_SRC, F,      alu,  cfg.lat_fcvt});
    set({Op::FMV_X_W},                                                  {F,      NO_SRC, NO_SRC, X,      alu,  cfg.lat_fmv});
    set({Op::FMV_W_X},                                                  {X,      NO_SRC, NO_SRC, F,      alu,  cfg.lat_fmv});
    set({Op::FLOOR},                                                    {F,      NO_SRC, NO_SRC, F,      alu,  cfg.lat_floor});
    set({Op::FBEQ, Op::FBNE, Op::FBLT, Op::FBGE},                       {F,      F,      NO_SRC, NO_DST, EX,   cfg.lat_fbranch});
    set({Op::FLUI},                                                     {NO_SRC, NO_SRC, NO_SRC, F,      alu,  cfg.lat_fmv});
    set({Op::FLHI},                                                     {F,      NO_SRC, NO_SRC, F,      alu,  cfg.lat_fmv});
    // ops of the FPU (fp_exec.sv); FP compares, sign ops and moves run in the ALU
    for (Op op : {Op::FADD, Op::FSUB, Op::FMUL, Op::FDIV, Op::FSQRT, Op::FMIN, Op::FMAX, Op::FCVT_W_S, Op::FCVT_S_W, Op::FLOOR})
        op_timing[(int)op].fpu = true;
    // FENCE, ECALL, EBREAK, INVALID: no registers, 0 EX latency (default row)
}

void Timing::loader_aa() {
    tx_done = aa_done = cfg.uart_byte_cycles;
    aa_seen = true;
}

void Timing::account(const Decoded& d, const ExecInfo& info) {

    // 0. stats: per-instr count
    instr_cnt[(int)d.op]++;

    // 1. IF
    b[IF] = std::max(cycle, pb[ID] + 1 - cfg.lat_IF);           // IF1, IF2 hold one instr each
    e[IF] = b[IF] + cfg.lat_IF;

    // 2. ID
    b[ID] = std::max(e[IF], pb[EX]);
    e[ID] = b[ID] + cfg.lat_ID;

    // 3. EX, start when operands are ready
    const OpTiming& t = op_timing[(int)d.op];
    b[EX] = std::max({e[ID], pb[MEM], ready[t.ex1][d.rs1], ready[t.ex2][d.rs2]});
    if (t.fpu || (t.dst == F && d.rd == fpu_rd) || (t.mem2 == F && d.rs2 == fpu_rd))
        b[EX] = std::max(b[EX], fpu_ready);     // one FPU op at a time; same fd and store data wait for its result too
    const bool fpu_alone = t.fpu && t.dst == F; // leaves EX at once, FPU finishes it beside later instrs (int rd: stays in EX)
    e[EX] = b[EX] + (fpu_alone ? 1 : t.fpu ? t.lat + FPU_RESULT_CLK : t.lat);

    // 4. MEM   
    b[MEM] = std::max({e[EX], pb[WB], ready[t.mem2][d.rs2]});     // load->store with same rs2 can forwarding MEM->MEM
    if (info.is_mem) {
        const uint64_t at = std::max(b[MEM], dmem_ready);       // dcache / MMIO takes the request
        const bool load = !info.is_store;
        uint64_t rsp = at + cfg.lat_mem;                        // load data out
        if (info.mem_addr == UART_TX_DATA && d.op == Op::SW) {   // TX store: into the TX FIFO, stalls only when full
            uint64_t put = at;
            while (!tx_start.empty() && tx_start.front() <= put) tx_start.pop_front();  // those bytes already left the FIFO
            if (tx_start.size() >= cfg.uart_tx_fifo) { put = tx_start.front(); tx_start.pop_front(); }   // full: wait until one leaves
            rsp = e[MEM] = put + cfg.lat_mmio;
            uint64_t start = std::max(e[MEM], tx_done);
            tx_start.push_back(start);
            tx_done = start + cfg.uart_byte_cycles;
        }
        else if (info.mem_addr == UART_RX_DATA && d.op == Op::LW && uart_rx_size()) {   // (no input: plain MMIO below)   // RX load: blocks until the byte has arrived
            uint64_t arrive = aa_done + cfg.server_delay + (rx_k + 1) * cfg.uart_byte_cycles;   // server sends back to back
            rsp = e[MEM] = std::max(at, arrive) + cfg.lat_mmio;
            if (!overrun_warned && rx_k + cfg.uart_rx_fifo < uart_rx_size()
                && aa_done + cfg.server_delay + (rx_k + 1 + cfg.uart_rx_fifo) * cfg.uart_byte_cycles <= at) {
                fprintf(stderr, "uart: RX FIFO overrun at input byte %llu (cycle %llu): board would lose input\n",
                        (unsigned long long)rx_k, (unsigned long long)at);
                overrun_warned = true;
                abnormal = true;            // board fails: input lost, exit status 2 (run goes on)
            }
            rx_k++;
        }
        else if (info.mem_addr >= 0xffff0000)   // MMIO 
            rsp = e[MEM] = at + cfg.lat_mmio;
        else if (!cache.access(info.mem_addr)) {    // cache miss: load waits for its word, store does not wait
            rsp += cfg.miss_penalty;
            e[MEM] = load ? rsp : at + cfg.lat_mem;
        }
        else e[MEM] = rsp;                      // cache hit

        // next request: a load blocks the port in its response clock, a miss until the whole line is in
        const bool miss = rsp > at + cfg.lat_mem && info.mem_addr < 0xffff0000;
        dmem_ready = miss ? rsp + cfg.refill_busy : load ? rsp + 1 : e[MEM];
    }
    else e[MEM] = b[MEM] + 1;       // not MEM, just pass through

    // 5. WB
    b[WB] = e[MEM];
    e[WB] = b[WB] + cfg.lat_WB;

    // Result ready: destination register usable from e[EX] / e[MEM] (load) / e[WB] (no forwarding)
    if (fpu_alone) {
        fpu_ready = b[EX] + t.lat + FPU_RESULT_CLK;
        fpu_rd = d.rd;
        ready[F][d.rd] = fpu_ready;
    }
    else ready[t.dst][d.rd] = std::max(ready[t.dst][d.rd], e[t.done]);
    ready[X][0] = 0;    // x0 always ready (f0 is a normal register)

    // Next instr cycle, branch penalty
    BrKind kind = branch.classify(d);
    if (kind == BrKind::NONE) cycle = b[IF] + 1;                    // no branch
    else {
        Prediction p = branch.predict(info.pc, b[IF]);              // at own IF: sees learning visible by b[IF]
        branch.resolve(d, kind, p, info.pc, info.next_pc, info.taken, e[EX]);   // learning visible from e[EX]
        bool hit = branch.enable && kind != BrKind::JALR && p.next_pc == info.next_pc;
        cycle = hit ? b[IF] + 1 : e[EX];                            // right: 0 bubbles; wrong: redirect at EX (IF1, IF2, ID flushed)
    }

    for (int i=0; i<5; i++) pb[i] = b[i], pe[i] = e[i]; 
}

/* TODO: pipeline FPU
use unit_ready[{IF, ID, ALU, FPU, MEM, WB}] instead of pb[s+1]
In this case, we can have ALU and FPU units separated.
*/
