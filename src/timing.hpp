#pragma once            // guard: safe to include many times
#include "sim.hpp"
#include "branch.hpp"
#include "cache.hpp"
#include "config.hpp"

enum Stage { IF, ID, EX, MEM, WB};

struct Timing{
    uint64_t cycle = 0;
    uint64_t b[5] = {0}, e[5] = {0};            // start/end time of 5-stage
    uint64_t pb[5] = {0}, pe[5] = {0};          // previous start/end time of 5-stage
    uint64_t ready[32] = {}, fready[32] = {};
    uint64_t tx_busy_until = 0;                 // UART TX idle from this cycle (sw to TX_DATA stalls until then)
    uint64_t instr_cnt[(int)Op::INVALID + 1] = {}; // executions per op (index = Op), Stat Report with -t
    TimingConfig cfg;                           // first: branch and cache are built from it
    Branch branch{cfg};
    Cache cache{cfg};

    void account(const Decoded& d, const ExecInfo& info);
};