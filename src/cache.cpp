#include "cache.hpp"

bool Cache::access(uint32_t addr) {
    tick++;
    uint32_t set = (addr >> CACHE_OFFSET_BITS) & (CACHE_SETS - 1);
    uint32_t tag = addr >> (CACHE_INDEX_BITS + CACHE_OFFSET_BITS);

    bool hit = false, first_use = false;
    for (uint8_t i=0; i<CACHE_WAYS; i++) {
        if (!sets[set][i].valid) {  // prevent invalid tag on first access becomes false hit/miss
            sets[set][i] = {true, tag, tick}; 
            first_use = true;
            break;
        }
        if (sets[set][i].tag == tag) { sets[set][i].last_use = tick, hit = true; break; }
    }

    if (hit) { hits++; return true; }

    // cache miss on first access
    misses++;
    if (first_use) return false;

    // cache miss, replace with LRU
    uint8_t lru_way = 0;
    uint64_t lru_tick = sets[set][0].last_use;
    for (uint8_t i=1; i<CACHE_WAYS; i++) {
        if (lru_tick > sets[set][i].last_use) lru_tick = sets[set][i].last_use, lru_way = i;
    }
    sets[set][lru_way] = {true, tag, tick};
    return false;
}