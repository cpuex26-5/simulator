#pragma once            // guard: safe to include many times
#include "sim.hpp"
#include "timing.hpp"
#include <fstream>

void phex(std::ostream &os, uint32_t x, int digits = 8);   // 0x + `digits` hex digits, zero-padded
// instruction text: raw = trace style, clean = aligned columns, plain = easy read (x2 = x2 + -96)
enum class InstrFmt { raw, clean, plain };
void print_instr(std::ostream &os, Decoded d, uint32_t pc, InstrFmt fmt = InstrFmt::raw);
const char *op_name(Op op);     // mnemonic, e.g. "addi", "fadd.s"

struct Log{
    std::ofstream f;
    
    void commit(Decoded d, ExecInfo info, uint64_t b[5]);
};