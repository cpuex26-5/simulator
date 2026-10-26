#include "debug.hpp"
#include "log.hpp"
#include <iostream>
#include <iomanip>
#include <string>
#include <cstring>
using namespace std;

static const char *xname[32] = {
    "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
    "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
    "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
    "s8",   "s9", "s10","s11","t3", "t4", "t5", "t6",
};
static const char *fname[32] = {
    "ft0", "ft1", "ft2",  "ft3",  "ft4", "ft5", "ft6",  "ft7",
    "fs0", "fs1", "fa0",  "fa1",  "fa2", "fa3", "fa4",  "fa5",
    "fa6", "fa7", "fs2",  "fs3",  "fs4", "fs5", "fs6",  "fs7",
    "fs8", "fs9", "fs10", "fs11", "ft8", "ft9", "ft10", "ft11",
};

bool Debugger::prompt(const Decoded &d) {
    string cmd;
    print_instr(cerr, d, pc);   // print current instruction (begin at first instruction)
    while (true) {
        cerr << "(sim) ";                                   // prompt on stderr: keeps the trace on stdout clean
        if (!getline(cin, cmd) || cmd == "q" || cmd == "quit") return false; // Ctrl-D   → quit
        if (cmd.empty()) { return true; }                   // enter        → execute one instruction

        if (cmd == "c") { step = false; return true; }      // "c"          → continue, no step

        if (cmd.rfind("until pc ", 0) == 0) {   // until pc <addr>          → (spike) run until just before specified pc
            uint64_t a;
            try { a = stoull(cmd.substr(9), nullptr, 0); }  // base 0: accepts 0x80 or 128
            catch (...) { cerr << "bad pc\n"; continue; }
            if (a % 4 || (a >> 2) >= IMEM_WORDS) { cerr << "bad pc\n"; continue; }
            break_pc = (uint32_t)a;
            step = false;
            return true;
        }

        if (cmd.rfind("until mem ", 0) == 0) {  // until mem <addr> <val>   → (spike) run until word dmem[addr] == val
            uint64_t a, v;
            try {
                string args = cmd.substr(10);
                size_t n;                                   // n = chars used by <addr>; <val> starts after
                a = stoull(args, &n, 0);                    // base 0: accepts 0x80 or 128
                v = stoull(args.substr(n), nullptr, 0);
            }
            catch (...) { cerr << "usage: until mem <addr> <val>\n"; continue; }
            if (a + 4 > DMEM_BYTES || v > UINT32_MAX) { cerr << "bad mem\n"; continue; }   // whole word inside dmem
            break_mem = (uint32_t)a;
            break_mem_val = (uint32_t)v;

            // check if mem val already matched.
            uint32_t w;
            std::memcpy(&w, dmem + break_mem, 4);
            if (w == break_mem_val) {
                cerr << "mem "; phex(cerr, break_mem); cerr << " is already "; phex(cerr, break_mem_val); cerr << "\n";
                // mem 0x00200000 is already 0x00000000
                step = true; 
                break_mem = UINT32_MAX;     // cleared when hits
                continue;                   // stay at prompt(), nothing executed (spike)
            }

            step = false;
            return true;
        }

        if (cmd.rfind("watch ", 0) == 0) {  // watch <addr>     → (gdb) stop just before a store touches addr
            uint64_t a;
            try { a = stoull(cmd.substr(6), nullptr, 0); }
            catch (...) { cerr << "bad mem\n"; continue; }
            if (a >= DMEM_BYTES) { cerr << "bad mem\n"; continue; }
            watch_mem = (uint32_t)a;
            step = false;
            return true;
        }

        if (cmd.rfind("awatch ", 0) == 0) { // awatch <addr>    → (gdb) stop just before a load or store touches addr
            uint64_t a;
            try { a = stoull(cmd.substr(7), nullptr, 0); }
            catch (...) { cerr << "bad mem\n"; continue; }
            if (a >= DMEM_BYTES) { cerr << "bad mem\n"; continue; }
            awatch_mem = (uint32_t)a;
            step = false;
            return true;
        }

        if (cmd == "r") {           // "r"  → dump all reg[], 4 per row (spike)
            for (int i=0; i<32; i++) {
                cerr << setw(4) << left << xname[i] << right << ": "; phex(cerr, reg[i]);
                cerr << ((i % 4 == 3) ? "\n" : "  ");
                // zero: 0x00000000  ra  : 0x0000000c  sp  : 0x07ffffe0  gp  : 0x00001c98
            }
        }
        else if (cmd == "f") {      // "f"  → dump all freg[], bit + float value, 2 per row
            for (int i = 0; i < 32; i++) {
                float v;
                memcpy(&v, &freg[i], 4);            // reinterpret bits as float (placeholder)
                cerr << setw(4) << left << fname[i] << right << ": "; phex(cerr, freg[i]);
                cerr << " (" << setw(14) << setprecision(7) << v << ")" << ((i % 2 == 1) ? "\n" : "  ");
                // fa0 : 0x3fc00000 (           1.5)  fa1 : 0x00000000 (             0)
            }
        }
        else if (cmd == "h") {      // "h"  → help docs
            cerr <<
                "enter                     | execute and print next instruction\n"
                "`c`                       | continue, no step\n"
                "`until pc <addr>`         | run until just before specified pc, cleared when hit\n"
                "`until mem <addr> <val>`  | run until word dmem[addr] == val, cleared when hit\n"
                "`watch <addr>`            | stop just before a store touches addr, not cleared when hit, one at a time\n"
                "`awatch <addr>`           | stop just before a load or store touches addr, not cleared when hit, one at a time\n"
                "`r`                       | dump all 32 reg[], 4 per row\n"
                "`f`                       | dump all 32 freg[], bit + float value, 2 per row\n"
                "`h`                       | help docs\n"
                "`q`, Ctrl-D               | quit\n";
        }
        else if (cmd.rfind("Who are you? ", 0) == 0) cerr << "Who are you?\n";
        else cerr << "unknown command\n";
    }
}

void Debugger::check_break(const Decoded &d) {  // check_break for until pc, until mem (spike), watch, awatch (gdb)
    // until pc, until mem (spike): one-shot, cleared when hit
    if (pc == break_pc) { step = true; break_pc = UINT32_MAX; }
    if (break_mem != UINT32_MAX) {
        uint32_t w;
        std::memcpy(&w, dmem + break_mem, 4);
        if (w == break_mem_val) { step = true; break_mem = UINT32_MAX; }
    }
    
    // watch, awatch (gdb): when store, load/store, not cleared when hit
    int bytes = 0; bool is_store = false;
    switch (d.op) {
    case Op::LB: 
    case Op::LBU:   bytes = 1; break;
    case Op::LH: 
    case Op::LHU:   bytes = 2; break;
    case Op::LW: 
    case Op::FLW:   bytes = 4; break;
    case Op::SB:    bytes = 1; is_store = true; break;
    case Op::SH:    bytes = 2; is_store = true; break;
    case Op::SW: 
    case Op::FSW:   bytes = 4; is_store = true; break;
    default: return;                        // not a memory instr
    }
    uint32_t addr = reg[d.rs1] + d.imm;     // effective address; regs not yet changed
    auto hits = [&](uint32_t w) { return w != UINT32_MAX && addr <= w && w < addr + bytes; };
    if ((is_store && hits(watch_mem)) || hits(awatch_mem)) step = true;
}