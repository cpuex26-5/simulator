#pragma once
#include "sim.hpp"
#include "log.hpp"
#include "callstack.hpp"
#include <string>
#include <vector>

// ---- rollback history (debug mode) ----
// one executed instruction = one record (40 bytes); the sim itself never goes back
struct Rec {
    uint32_t pc, instr;
    uint32_t reg_old, reg_new;      // valid if reg_kind != 0
    uint32_t mem_addr;              // valid if mem_bytes != 0
    uint32_t mem_old, mem_new;      // low mem_bytes bytes used
    uint8_t  rd;
    uint8_t  reg_kind;              // 0 = no write, 'x' or 'f'
    uint8_t  mem_bytes;             // 0 = no store, 1 / 2 / 4
    RasOp    bt_op;                 // call stack change: NONE / PUSH / POP / POP_PUSH (CallStack::last)
    Frame    bt_popped;             // valid if bt_op is POP / POP_PUSH
};
constexpr uint64_t HIST = 1024;     // ring size, power of two (manual rollback only)
constexpr int      WIN  = 32;       // executed rows on the TUI (row 33 = gray next instr)

struct Debugger{
    bool step = true;                   // always stop at begin
    uint32_t break_pc = UINT32_MAX;     // until pc <addr>  (spike)
    uint32_t break_mem = UINT32_MAX, break_mem_val = 0;     // until mem <addr> <val> (spike)
    uint32_t watch_mem = UINT32_MAX;    // watch <addr>     (gdb)
    uint32_t awatch_mem = UINT32_MAX;   // awatch <addr>    (gdb)

    bool prompt(const Decoded &d);      // main loop of debugger
    void check_break(const Decoded &d); // check_break: until pc, mem (spike), watch, awatch (gdb)
    void finish();                      // after the main loop: program halted, stay until q

    // rollback history: ring of the last HIST executed instructions
    std::vector<Rec> hist = std::vector<Rec>(HIST);
    uint64_t total = 0;                 // records ever pushed; newest = total - 1
    uint32_t pre_x, pre_f, pre_addr, pre_old;   // state just before execute()
    uint8_t  pre_bytes;
    void before(const Decoded &d);                      // call just before execute(d)
    void after(const Decoded &d, const ExecInfo &info); // call just after execute(d)

    // view: registers as they were just AFTER record `mark` ran (mark == total - 1 = live)
    uint32_t vx[32], vf[32];
    int64_t  mark = -1, top = 0;        // marked record, first record shown in the window
    void view_live();                   // marker to newest, copy live registers
    bool back();                        // false = oldest kept record reached
    bool fwd();                         // false = at newest
    uint8_t mem_at(uint32_t addr) const;   // memory byte as it was at the marker
    std::vector<Frame> stack_at(uint32_t &cur_pc) const;   // call stack as it was at the marker + its current pc

private:
    enum { STAY, RUN, QUIT, UNKNOWN };      // UNKNOWN = STAY after "unknown command" (TUI status says so)
    int  command(const std::string &cmd);   // old prompt commands, shared by both pages
    bool key_loop(const Decoded *next);     // raw-mode prompt; next = nullptr after halt
    bool line_loop(const Decoded &d);       // stdin not a terminal: plain getline prompt
    void redraw(const Decoded *next);       // draw the TUI
    void show_tui(bool on);                 // enter / leave the TUI
    void page(bool tui, const Decoded *next);   // switch to the TUI (true) / CLI (false)
    void cli_prompt();                      // reprint "(sim) <typed>" on the CLI
    bool edit_key(int k);                   // emacs-style editing of buf at cur; true = handled
    void history(bool prev);                // previous / next command into buf

    bool on_tui = false;                // which page is showing
    bool quit = false;
    std::string buf;                    // typed command, kept across pages
    std::vector<std::string> cmds;      // CLI command history (↑ / ↓), like a shell
    size_t cmd_pos = 0;                 // position while browsing; cmds.size() = the line being typed
    std::string draft;                  // the line being typed, kept while browsing history
    size_t cur = 0;                     // cursor in buf (0 = before the first char)
    std::string yank;                   // last text cut by Ctrl-K / U / W, Alt-d (Ctrl-Y pastes it)
    std::string status;                 // one-line message on the TUI
    InstrFmt view = InstrFmt::clean;    // TUI instruction view: clean isa or plain (Tab, `isa`, `plain`)
};
