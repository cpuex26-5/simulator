#pragma once
#include "sim.hpp"

struct Debugger{
    bool step = true;                   // always stop at begin
    uint32_t break_pc = UINT32_MAX;     // until pc <addr>  (spike)
    uint32_t break_mem = UINT32_MAX, break_mem_val = 0;     // until mem <addr> <val> (spike)
    uint32_t watch_mem = UINT32_MAX;    // watch <addr>     (gdb)
    uint32_t awatch_mem = UINT32_MAX;   // awatch <addr>    (gdb)
    
    bool prompt(const Decoded &d);      // main loop of debugger
    void check_break(const Decoded &d); // check_break: until pc, mem (spike), watch, awatch (gdb)
};