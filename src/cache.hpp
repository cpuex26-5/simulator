#pragma once            // guard: safe to include many times
#include "sim.hpp"

// about 284 KiB left from imem[] (no parity bits: ~540 - 4 * 64 KiB)
// CACHE_SIZE = 4 bytes * (1 << CACHE_INDEX_BITS) * (1 << CACHE_OFFSET_BITS) * CACHE_WAYs
// CACHE_INDEX_BITS + CACHE_OFFSET_BITS <= 16 (1-way)
#define CACHE_OFFSET_BITS 4                              // 16 B line
#define CACHE_INDEX_BITS  10                             // 1024 sets
#define CACHE_WAYS        1                              // direct-mapped

#define CACHE_LINE_BYTES  (1 << CACHE_OFFSET_BITS)
#define CACHE_SETS        (1 << CACHE_INDEX_BITS)
#define CACHE_LINES       (CACHE_SETS * CACHE_WAYS)
#define CACHE_BYTES       (CACHE_LINES * CACHE_LINE_BYTES) // 16 KiB
#define CACHE_TAG_BITS    (32 - CACHE_INDEX_BITS - CACHE_OFFSET_BITS)

// TODO: config cache instead?
struct Cache{
    struct Line { bool valid = false; uint32_t tag = 0; uint64_t last_use = 0; };
    Line sets[CACHE_SETS][CACHE_WAYS];
    uint64_t tick = 0, hits = 0, misses = 0;

    bool access(uint32_t addr);
};