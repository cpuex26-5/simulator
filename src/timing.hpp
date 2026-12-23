#pragma once            // guard: safe to include many times
#include <deque>
#include "sim.hpp"
#include "branch.hpp"
#include "cache.hpp"
#include "config.hpp"

enum Stage { IF, ID, EX, MEM, WB};

// what one op reads / writes, looked up by Op (built once from timing.cfg)
enum RegFile : uint8_t { NO_SRC, X, F, NO_DST };    // row of ready[][]
struct OpTiming {
    RegFile ex1 = NO_SRC, ex2 = NO_SRC;     // rs1 / rs2 needed at the start of EX
    RegFile mem2 = NO_SRC;                  // rs2 needed at the start of MEM (store data, load_forward 1)
    RegFile dst = NO_DST;                   // rd
    Stage done = EX;                        // rd usable from e[done]
    uint64_t lat = 0;                       // EX latency
    bool fpu = false;                       // runs in the FPU
};

struct Timing{
    uint64_t cycle = 0;
    uint64_t b[5] = {0}, e[5] = {0};            // start/end time of 5-stage
    uint64_t pb[5] = {0}, pe[5] = {0};          // previous start/end time of 5-stage
    uint64_t ready[4][32] = {};                 // [RegFile][reg]: usable from; NO_SRC row stays 0, NO_DST row is never read
    uint64_t dmem_ready = 0;                    // dcache / MMIO takes the next request from
    uint64_t fpu_ready = 0;                     // result of the FPU op in flight usable, next FPU op may start
    uint8_t fpu_rd = 0;                         // its fd
    // UART (TX FIFO + wire, RX arrival from server.py)
    std::deque<uint64_t> tx_start;              // wire start time of queued TX bytes not yet on the wire
    uint64_t tx_done = 0;                       // wire finishes the last queued TX byte
    uint64_t aa_done = 0;                       // wire finishes the boot loader's 0xaa (valid when aa_seen)
    bool aa_seen = false;                       // loader_aa() ran (-i given: server.py run)
    uint64_t rx_k = 0;                          // RX bytes read so far
    bool overrun_warned = false;
    uint64_t instr_cnt[(int)Op::INVALID + 1] = {}; // executions per op (index = Op), Stat Report with -t
    TimingConfig cfg;                           // first: branch and cache are built from it
    Branch branch{cfg};
    Cache cache{cfg};
    OpTiming op_timing[(int)Op::INVALID + 1];

    Timing(const char *config = nullptr);       // config: --config FILE, nullptr = timing.cfg

    void account(const Decoded& d, const ExecInfo& info);
    void loader_aa();                           // boot loader sends 0xaa as the CPU starts (cycle 0); call before the first account()
};