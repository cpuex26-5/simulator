#pragma once            // guard: safe to include many times
#include <cstdint>
#include "timing.hpp"

// Stat Report after the run.
// timing = nullptr without -t: only instr count is known then.
// sort: per-instr count most executed first (false = enum order, to diff two runs)
void stat_print(uint64_t instr_count, const Timing *timing, bool sort);                     // text to stderr
bool stat_json(const char *path, uint64_t instr_count, const Timing *timing, bool sort);    // --json FILE; false if FILE can't be written
