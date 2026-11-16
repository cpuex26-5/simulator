#pragma once            // guard: safe to include many times
#include "sim.hpp"
#include "config.hpp"
#include <vector>

// geometry from timing.cfg: cache_ways, cache_offset_bits, cache_index_bits
// about 284 KiB left from imem[] (no parity bits: ~540 - 4 * 64 KiB)
// cache bytes = (1 << cache_index_bits) sets * cache_ways * (1 << cache_offset_bits) B line
struct Cache{
    struct Line { bool valid = false; uint32_t tag = 0; uint64_t last_use = 0; };
    uint32_t ways, offset_bits, index_bits;
    uint32_t sets;                  // 1 << index_bits
    std::vector<Line> lines;        // sets * ways, set s = lines[s * ways .. s * ways + ways - 1]
    uint64_t tick = 0, hits = 0, misses = 0;

    explicit Cache(const TimingConfig& cfg);
    bool access(uint32_t addr);
};