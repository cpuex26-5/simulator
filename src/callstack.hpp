#pragma once
#include "sim.hpp"
#include "branch.hpp"
#include <cstdio>
#include <string>
#include <vector>

// ---- shadow call stack: backtrace ----
// jal / jalr read as calls and returns with the RAS's x1/x5 rule (Branch::ras_op), no depth limit.
// Debug view only: never changes registers, memory or timing.

struct Frame { uint32_t func, call_pc; };   // func = entry (jump target), call_pc = the jal / jalr that called it

struct CallStack {
    std::vector<Frame> f;           // f[0] = outermost call, back() = innermost
    RasOp last = RasOp::NONE;       // what the last instr did, as applied (pop on empty = no pop), for rollback
    Frame popped = {};              // valid if last is POP / POP_PUSH

    // after execute(d); a jump that faulted (halted) leaves the stack as it was
    void update(const Decoded &d, const ExecInfo &info) {
        last = RasOp::NONE;
        if ((d.op != Op::JAL && d.op != Op::JALR) || halted) return;
        apply(Branch::ras_op(d), {info.next_pc, info.pc});
    }
    void apply(RasOp op, Frame call);

    // one line per frame, innermost first: "#0 <cur_pc> in <func>", "#1 <call instr> in <caller>", ...,
    // last line = the program entry (ENTRY); every pc = the instruction that function is on now
    static std::vector<std::string> rows(const std::vector<Frame> &s, uint32_t cur_pc);
    static void print(FILE *out, const std::vector<Frame> &s, uint32_t cur_pc);   // "backtrace:" + rows
};

extern CallStack callstack;
