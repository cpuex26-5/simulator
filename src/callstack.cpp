#include "callstack.hpp"
using namespace std;

CallStack callstack;

// PUSH = call (rd = x1/x5), POP = return (rs1 = x1/x5), POP_PUSH = both (Branch::ras_op)
void CallStack::apply(RasOp op, Frame call) {
    bool pop  = (op == RasOp::POP || op == RasOp::POP_PUSH) && !f.empty();   // return with nothing to return from: no pop
    bool push = op == RasOp::PUSH || op == RasOp::POP_PUSH;
    if (pop) { popped = f.back(); f.pop_back(); }
    if (push) f.push_back(call);
    last = pop && push ? RasOp::POP_PUSH : pop ? RasOp::POP : push ? RasOp::PUSH : RasOp::NONE;
}

vector<string> CallStack::rows(const vector<Frame> &s, uint32_t cur_pc) {
    vector<string> out;
    size_t n = s.size();
    char tmp[64];
    for (size_t i = 0; i <= n; i++) {
        uint32_t at   = i == 0 ? cur_pc : s[n - i].call_pc;     // #0: current pc, #1..: the call into the frame above
        uint32_t func = i < n ? s[n - 1 - i].func : ENTRY;      // last row: the program entry
        snprintf(tmp, sizeof tmp, "#%-2zu 0x%08x in 0x%08x", i, at, func);
        out.push_back(tmp);
    }
    return out;
}

void CallStack::print(FILE *out, const vector<Frame> &s, uint32_t cur_pc) {
    fprintf(out, "backtrace:\n");
    for (const string &r : rows(s, cur_pc)) fprintf(out, "  %s\n", r.c_str());
    // backtrace:
    //   #0  0x0000001c in 0x00000018
    //   #1  0x00000010 in 0x00000010
    //   #2  0x00000004 in 0x00000000
}
