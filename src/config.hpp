#pragma once
#include "sim.hpp"

#define TIME_CONFIG_PATH "config/timing.cfg"
#define OPT_CONFIG_PATH "config/opt.cfg"

struct TimingConfig{
    // default when config file/key missing
    uint64_t lat_IF = 1, lat_ID = 1, lat_alu = 1, lat_mem = 1, lat_WB = 1;
    uint64_t lat_fadd = 2, lat_fmul = 3, lat_fdiv = 10, lat_fsqrt = 10;
    uint64_t lat_fcmp = 1, lat_fcvt = 2, lat_fmv = 1;
    uint64_t lat_mmio = 1;   // MMIO access (UART/7seg), bypasses cache
    uint64_t uart_tx_cycles = 10420;   // UART busy per TX byte: 10 bits x 2 x CLK_PER_HALF_BIT(521)
    uint64_t miss_penalty = 20;
    uint64_t forward = 1;    // act as boolean; 0 = no forwarding

    TimingConfig();   // auto load config file (timing.cfg)
};

struct OptConfig{
    bool timing = false, log = false, debug = false;

    OptConfig();    // auto load config file (opt.cfg)
};