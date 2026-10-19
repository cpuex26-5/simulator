#pragma once            // guard: safe to include many times
#include "sim.hpp"
#include "cache.hpp"
#include "config.hpp"

struct Timing{
    uint64_t cycle = 0;
    uint64_t ready[32] = {}, fready[32] = {};
    Cache cache;
    TimingConfig cfg;

    void account(const Decoded& d, const ExecInfo& info);
};