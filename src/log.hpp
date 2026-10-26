#pragma once            // guard: safe to include many times
#include "sim.hpp"
#include "timing.hpp"
#include <fstream>

void phex(std::ostream &os, uint32_t x, int digits = 8);   // 0x + `digits` hex digits, zero-padded
void print_instr(std::ostream &os, Decoded d, uint32_t pc);

struct Log{
    std::ofstream f;
    
    void commit(Decoded d, ExecInfo info, uint64_t b[5]);
};