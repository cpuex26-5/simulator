#pragma once
#include "sim.hpp"
#include <vector>
#include <utility>

#define TIME_CONFIG_PATH "config/timing.cfg"
#define OPT_CONFIG_PATH "config/opt.cfg"

struct TimingConfig{
    // default when config file/key missing
    uint64_t lat_IF = 2, lat_ID = 1, lat_alu = 1, lat_mem = 1, lat_WB = 1;      // lat_IF: IF1, IF2
    uint64_t lat_fadd = 3, lat_fmul = 1, lat_fdiv = 2, lat_fsqrt = 2;      // fpu-memory main testbench LATENCY (2026-12-14)
    uint64_t lat_fcmp = 1, lat_fcvt = 2, lat_fmv = 1;      // lat_fmv: fmv.x.w/fmv.w.x, flui/flhi
    uint64_t lat_fsgnj = 1;  // fsgnj/fsgnjn/fsgnjx (placeholder, not in FPU team table yet)
    uint64_t lat_floor = 1;    // fpu-memory floor.sv, one register stage
    uint64_t lat_fbranch = 1;  // fbeq/fbne/fblt/fbge; compared in EX like the int branches (Core pipeline_core.sv)
    uint64_t lat_mmio = 1;   // MMIO access (UART/7seg), bypasses cache
    uint64_t uart_byte_cycles = 1000;  // clk per UART byte, RX and TX: 100 MHz / 1 Mbaud, 10 bits x 100 clk
    uint64_t uart_rx_fifo = 2048;      // RX FIFO depth in bytes (fpu-memory docs/uart_protcol.md); input the program has not read yet beyond it is lost
    uint64_t uart_tx_fifo = 256;       // TX FIFO depth in bytes (fpu-memory docs/uart_protcol.md); TX store stalls only when it is full
    uint64_t server_delay = 0;         // clk from 0xaa leaving the wire to the first data byte starting; unknown, measure on board
    uint64_t clk_mhz = 100;            // FPGA clock (board min-rt run 2026-12-20, 沼野), only for the seconds in the Stat Report
    uint64_t miss_penalty = 51;        // extra clk of a miss over a hit: 52 clk request to data, measured on board at 100 MHz with 64 B lines (2026-12-21)
    uint64_t refill_busy = 6;          // clk after the first word of a miss until the whole line is in and the dcache takes the next request; measured on board at 100 MHz (2026-12-21)
    // cache: team fpu-memory memory_subsystem.sv (2026-12-19) = 2-way, 64 B line x 256 sets = 32 KiB
    uint64_t cache_ways = 2;         // 1 = direct-mapped
    uint64_t cache_offset_bits = 6;  // line = 1 << offset_bits bytes
    uint64_t cache_index_bits = 8;   // sets = 1 << index_bits (lines = sets * ways)
    // forwarding
    uint64_t forward = 1;    // act as boolean; 0 = no forwarding
    uint64_t load_forward = 0;   // 1 = load value forwarded from MEM (1 stall); 0 = only from WB like Core (2 stalls, load->store data 1 stall); needs forward 1
    // branch prediction
    uint64_t bp_enable = 1;  // 0 = every control instr waits for EX
    uint64_t use_gshare = 1; // 0 = Bimodal, 1 = GShare
    uint64_t ghr_width = 8;  // GShare history bits, 1..8
    uint64_t ras_enable = 1; // return address stack
    uint64_t ras_depth = 32; // >= 1

    TimingConfig(const char *file = nullptr);   // auto load config file (timing.cfg), or --config FILE

    // every timing.cfg key (name, field), in timing.cfg order: load, Stat Report and --json all read this one table
    static const std::vector<std::pair<const char*, uint64_t TimingConfig::*>> &keys();
};

struct OptConfig{
    bool timing = false, log = false, debug = false;
    bool stat_sort = true;      // per-instr count: 1 = most executed first, 0 = enum order (diff two runs)

    OptConfig(const char *file = nullptr);    // auto load config file (opt.cfg), or --config FILE
};