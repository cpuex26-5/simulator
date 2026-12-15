#pragma once
#include "sim.hpp"
#include <vector>
#include <utility>

#define TIME_CONFIG_PATH "config/timing.cfg"
#define OPT_CONFIG_PATH "config/opt.cfg"

struct TimingConfig{
    // default when config file/key missing
    uint64_t lat_IF = 1, lat_ID = 1, lat_alu = 1, lat_mem = 1, lat_WB = 1;
    uint64_t lat_fadd = 3, lat_fmul = 1, lat_fdiv = 2, lat_fsqrt = 2;      // fpu-memory main testbench LATENCY (2026-12-14)
    uint64_t lat_fcmp = 1, lat_fcvt = 2, lat_fmv = 1;      // lat_fmv: fmv.x.w/fmv.w.x, flui/flhi
    uint64_t lat_fsgnj = 1;  // fsgnj/fsgnjn/fsgnjx (placeholder, not in FPU team table yet)
    uint64_t lat_floor = 2;    // fpu-memory floor_tb.sv LATENCY
    uint64_t lat_fbranch = 2;  // fbeq/fbne/fblt/fbge; not in the core yet, 沼野 expects 2 (2026-12-09)
    uint64_t lat_mmio = 1;   // MMIO access (UART/7seg), bypasses cache
    uint64_t uart_byte_cycles = 800;   // clk per UART byte, RX and TX: 80 MHz / 1 Mbaud, 10 bits x 80 clk (Core Pipeline/vivado/README.md UART_CLK_PER_HALF_BIT = 40)
    uint64_t uart_rx_fifo = 2048;      // RX FIFO depth in bytes (fpu-memory docs/uart_protcol.md); input the program has not read yet beyond it is lost
    uint64_t uart_tx_fifo = 256;       // TX FIFO depth in bytes (fpu-memory docs/uart_protcol.md); TX store stalls only when it is full
    uint64_t server_delay = 0;         // clk from 0xaa leaving the wire to the first data byte starting; unknown, measure on board
    uint64_t clk_mhz = 80;             // FPGA clock (Core Pipeline/vivado/README.md 80 MHz build, also the clock miss_penalty was measured at), only for the seconds in the Stat Report
    uint64_t miss_penalty = 42;        // extra clk of a miss over a hit: 43 clk request to data, measured on board at 80 MHz (水澤 2026-12-07)
    // cache: team fpu-memory memory_subsystem.sv (2026-12-10) = direct-mapped, 16 B line x 2048 = 32 KiB
    uint64_t cache_ways = 1;         // 1 = direct-mapped
    uint64_t cache_offset_bits = 4;  // line = 1 << offset_bits bytes
    uint64_t cache_index_bits = 11;  // sets = 1 << index_bits (lines = sets * ways)
    // forwarding
    uint64_t forward = 1;    // act as boolean; 0 = no forwarding
    uint64_t load_forward = 0;   // 1 = load value forwarded from MEM (1 stall); 0 = only from WB like Core (2 stalls, load->store data stalls too); needs forward 1
    // branch prediction
    uint64_t bp_enable = 1;  // 0 = every control instr waits for EX
    uint64_t use_gshare = 0; // 0 = Bimodal, 1 = GShare
    uint64_t ghr_width = 8;  // GShare history bits, 1..8
    uint64_t ras_enable = 1; // return address stack
    uint64_t ras_depth = 32; // >= 1

    TimingConfig();   // auto load config file (timing.cfg)

    // every timing.cfg key (name, field), in timing.cfg order: load, Stat Report and --json all read this one table
    static const std::vector<std::pair<const char*, uint64_t TimingConfig::*>> &keys();
};

struct OptConfig{
    bool timing = false, log = false, debug = false;
    bool stat_sort = true;      // per-instr count: 1 = most executed first, 0 = enum order (diff two runs)

    OptConfig();    // auto load config file (opt.cfg)
};