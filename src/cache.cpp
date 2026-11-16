#include "cache.hpp"
#include <cstdio>
#include <cstdlib>

Cache::Cache(const TimingConfig& cfg)
    : ways(cfg.cache_ways), offset_bits(cfg.cache_offset_bits), index_bits(cfg.cache_index_bits) {
    if (ways == 0 || offset_bits + index_bits > 31) {
        fprintf(stderr, "timing.cfg: bad cache config (cache_ways >= 1, cache_offset_bits + cache_index_bits <= 31)\n");
        exit(1);
    }
    sets = 1u << index_bits;
    lines.resize((size_t)sets * ways);
}

bool Cache::access(uint32_t addr) {
    tick++;
    uint32_t set = (addr >> offset_bits) & (sets - 1);
    uint32_t tag = addr >> (index_bits + offset_bits);
    Line *s = &lines[(size_t)set * ways];

    bool hit = false, first_use = false;
    for (uint32_t i=0; i<ways; i++) {
        if (!s[i].valid) {  // prevent invalid tag on first access becomes false hit/miss
            s[i] = {true, tag, tick};
            first_use = true;
            break;
        }
        if (s[i].tag == tag) { s[i].last_use = tick, hit = true; break; }
    }

    if (hit) { hits++; return true; }

    // cache miss on first access
    misses++;
    if (first_use) return false;

    // cache miss, replace with LRU
    uint32_t lru_way = 0;
    uint64_t lru_tick = s[0].last_use;
    for (uint32_t i=1; i<ways; i++) {
        if (lru_tick > s[i].last_use) lru_tick = s[i].last_use, lru_way = i;
    }
    s[lru_way] = {true, tag, tick};
    return false;
}
