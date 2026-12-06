#include "debug.hpp"
#include "log.hpp"
#include "decode.hpp"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <csignal>
#include <termios.h>
#include <unistd.h>
#include <poll.h>
#include <sys/ioctl.h>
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

// ---- terminal: raw mode, alternate screen, Ctrl-C ----

static volatile sig_atomic_t interrupted = 0;  // set by Ctrl-C, read by check_break / key_loop
static void on_sigint(int) { interrupted = 1; }
static volatile sig_atomic_t resized = 0;      // set by a terminal resize, read by key_loop
static void on_winch(int) { resized = 1; }

static termios saved_tio;
static bool raw_on = false, alt_on = false;

static void raw(bool on) {
    if (on == raw_on) return;
    if (on) {
        tcgetattr(0, &saved_tio);
        termios t = saved_tio;
        t.c_lflag &= ~(ICANON | ECHO);      // keys arrive at once, we echo ourselves; ISIG kept (Ctrl-C)
        t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0;
#ifdef VDSUSP
        t.c_cc[VDSUSP] = _POSIX_VDISABLE;   // macOS: Ctrl-Y would suspend the sim; here it pastes
#endif
        tcsetattr(0, TCSANOW, &t);
    } else tcsetattr(0, TCSANOW, &saved_tio);
    raw_on = on;
}

static void restore_terminal() {        // atexit: never leave the shell in raw mode / on the TUI
    if (alt_on) { cerr << "\x1b[?7h\x1b[?1000l\x1b[?1006l\x1b[?1049l" << flush; alt_on = false; }
    raw(false);
}

static void install_handlers() {
    static bool done = false;
    if (done) return;
    struct sigaction sa = {};
    sa.sa_handler = on_sigint;          // no SA_RESTART: read() at the prompt returns EINTR
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sa.sa_handler = on_winch;           // resize: read() at the prompt returns EINTR, TUI redraws
    sigaction(SIGWINCH, &sa, nullptr);
    atexit(restore_terminal);
    done = true;
}

// after ESC: Up/Down/Right/Left -> 'A'/'B'/'C'/'D', Shift-↑ / Shift-↓ and wheel up/down -> 'P'/'N' (TUI marker),
// left click -> 'K' with *row, Shift-→ / Shift-← -> 'T'/'L' (page switch), Home/End -> 'H'/'F', Delete -> 'X',
// Alt-b / Alt-f / Alt-d -> 'b'/'f'/'d' (Alt-← / → -> 'b'/'f' too), Alt-Backspace -> 'w', else 0
static int read_esc(int *row) {
    unsigned char c;
    pollfd p = {0, POLLIN, 0};
    if (poll(&p, 1, 50) <= 0 || read(0, &c, 1) != 1) return 0;     // lone Esc: wait ~50 ms
    if (c == 'b' || c == 'f' || c == 'd') return c;     // Alt-<key> = ESC <key>
    if (c == 127 || c == 8) return 'w';                 // Alt-Backspace = ESC DEL
    if (c == 'O') {                     // ESC O H / ESC O F: Home / End in some terminals
        if (read(0, &c, 1) != 1) return 0;
        return c == 'H' || c == 'F' ? c : 0;
    }
    if (c != '[') return 0;
    if (read(0, &c, 1) != 1) return 0;
    if ((c >= 'A' && c <= 'D') || c == 'H' || c == 'F') return c;
    if (c >= '0' && c <= '9') {         // ESC [ <n> ~ : 1/7 Home, 4/8 End, 3 Delete
        string s(1, (char)c);
        while (read(0, &c, 1) == 1 && (c < 0x40 || c > 0x7e)) s += (char)c;
        if (s == "1;2" && c == 'C') return 'T';     // Shift-→: to the TUI
        if (s == "1;2" && c == 'D') return 'L';     // Shift-←: to the CLI
        if (s == "1;2" && c == 'A') return 'P';     // Shift-↑: TUI marker up
        if (s == "1;2" && c == 'B') return 'N';     // Shift-↓: TUI marker down
        if ((s == "1;3" || s == "1;9") && (c == 'C' || c == 'D'))
            return c == 'C' ? 'f' : 'b';            // Alt-→ / ← (xterm 1;3, iTerm2 1;9): word right / left; Ctrl-← / → left to macOS (Spaces)
        if (c != '~') return 0;         // other modified keys (e.g. Ctrl-↑): ignored
        if (s == "1" || s == "7") return 'H';
        if (s == "4" || s == "8") return 'F';
        if (s == "3") return 'X';
        return 0;
    }
    if (c == '<') {                     // SGR mouse: ESC [ < btn ; col ; row M (press) / m (release)
        string s;
        while (read(0, &c, 1) == 1 && c != 'M' && c != 'm') s += (char)c;
        int btn, col;
        if (c != 'M' || sscanf(s.c_str(), "%d;%d;%d", &btn, &col, row) != 3) return 0;
        if (btn == 0)  return 'K';      // left click
        if (btn == 64) return 'P';      // wheel up   = Shift-↑
        if (btn == 65) return 'N';      // wheel down = Shift-↓
        return 0;
    }
    while ((c < 0x40 || c > 0x7e) && read(0, &c, 1) == 1) {}      // other sequence: skip to its last byte
    return 0;
}

// after a UTF-8 lead byte: read the rest; ∫ (Option-b) / ƒ (Option-f) / ∂ (Option-d) -> 'b'/'f'/'d', else 0
static int option_key(unsigned char lead) {
    int n = lead >= 0xf0 ? 3 : lead >= 0xe0 ? 2 : 1;
    string u(1, (char)lead);
    unsigned char c;
    pollfd p = {0, POLLIN, 0};
    while (n-- > 0 && poll(&p, 1, 50) > 0 && read(0, &c, 1) == 1) u += (char)c;
    if (u == "\u222b") return 'b';     // ∫
    if (u == "\u0192") return 'f';     // ƒ
    if (u == "\u2202") return 'd';     // ∂
    return 0;
}

static string asm_of(const Decoded &d, uint32_t at, InstrFmt fmt) {   // print_instr without the newline
    ostringstream os;
    print_instr(os, d, at, fmt);
    string s = os.str();
    if (!s.empty() && s.back() == '\n') s.pop_back();
    return s;
}

// help docs: `h` on the CLI, and under the TUI window
static void print_help(ostream &os) {
    os <<
        "enter                     | execute and print next pc & instruction\n"
        "`c`                       | continue, no step\n"
        "`until pc <addr>`         | run until just before specified pc, cleared when hit\n"
        "`until mem <addr> <val>`  | run until word dmem[addr] == val, cleared when hit\n"
        "`watch <addr>`            | stop just before a store touches addr, not cleared when hit, one at a time\n"
        "`awatch <addr>`           | stop just before a load or store touches addr, not cleared when hit, one at a time\n"
        "`r`                       | dump all 32 reg[], 4 per row\n"
        "`f`                       | dump all 32 freg[], bit + float value, 2 per row\n"
        "`bt`                      | backtrace (call stack), innermost first\n"
        "`h`, `help`               | help docs\n"
        "`q`, `quit`               | quit\n"
        "Ctrl-C                    | stop a run (c / until / watch) at the next instruction; at the prompt, clear the typed text\n"
        "Shift-→ / ←, `tui`, `cli` | TUI (last instructions + registers + call stack) / back to CLI\n"
        "↑ / ↓, Ctrl-P / N         | previous / next command\n"
        "Ctrl-A / E, Home / End    | cursor to line start / end\n"
        "← / →, Ctrl-B / F         | cursor one char left / right\n"
        "Alt-b / f, Alt-← / →      | cursor one word left / right\n"
        "Backspace, Ctrl-H         | delete char left\n"
        "Delete, Ctrl-D            | delete char under cursor (Ctrl-D never quits)\n"
        "Ctrl-W U K, Alt-d         | cut word left / to line start / to line end / word right (Alt-Backspace: word left)\n"
        "Ctrl-Y T L                | paste the last cut / swap two chars / clear the CLI screen (TUI: redraw)\n"
        "Shift-↑ / ↓, wheel, click | TUI: move the marker through the last 1024 instructions\n"
        "Tab, `isa`, `plain`       | TUI instruction view: isa (addi x2, x2, -96) / plain (x2 = x2 + -96)\n";
}

// one command typed at "(sim) ", same on both pages
// STAY = stay at the prompt, RUN = execute (step or run to a break), QUIT, UNKNOWN = not a command (stay)
int Debugger::command(const string &cmd) {
    if (cmd == "q" || cmd == "quit") return QUIT;
    if (cmd.empty()) return RUN;                        // enter        → execute one instruction
    if (cmd == "tui" || cmd == "cli") {                 // reached only without a terminal (key_loop switches pages itself)
        cerr << "no TUI: stdin / stderr is not a terminal\n";
        return STAY;
    }
    if (cmd == "isa" || cmd == "plain") {               // TUI instruction view (also Tab on the TUI)
        view = cmd == "plain" ? InstrFmt::plain : InstrFmt::clean;
        cerr << "TUI view: " << cmd << "\n";
        return STAY;
    }

    if (cmd == "c") { step = false; return RUN; }      // "c"          → continue, no step

    if (cmd.rfind("until pc ", 0) == 0) {   // until pc <addr>          → (spike) run until just before specified pc
        uint64_t a;
        try { a = stoull(cmd.substr(9), nullptr, 0); }  // base 0: accepts 0x80 or 128
        catch (...) { cerr << "bad pc\n"; return STAY; }
        if (a % 4 || (a >> 2) >= IMEM_WORDS) { cerr << "bad pc\n"; return STAY; }
        break_pc = (uint32_t)a;
        step = false;
        return RUN;
    }

    if (cmd.rfind("until mem ", 0) == 0) {  // until mem <addr> <val>   → (spike) run until word dmem[addr] == val
        uint64_t a, v;
        try {
            string args = cmd.substr(10);
            size_t n;                                   // n = chars used by <addr>; <val> starts after
            a = stoull(args, &n, 0);                    // base 0: accepts 0x80 or 128
            v = stoull(args.substr(n), nullptr, 0);
        }
        catch (...) { cerr << "usage: until mem <addr> <val>\n"; return STAY; }
        if (a + 4 > DMEM_BYTES || v > UINT32_MAX) { cerr << "bad mem\n"; return STAY; }   // whole word inside dmem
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
            return STAY;                   // stay at prompt(), nothing executed (spike)
        }

        step = false;
        return RUN;
    }

    if (cmd.rfind("watch ", 0) == 0) {  // watch <addr>     → (gdb) stop just before a store touches addr
        uint64_t a;
        try { a = stoull(cmd.substr(6), nullptr, 0); }
        catch (...) { cerr << "bad mem\n"; return STAY; }
        if (a >= DMEM_BYTES) { cerr << "bad mem\n"; return STAY; }
        watch_mem = (uint32_t)a;
        step = false;
        return RUN;
    }

    if (cmd.rfind("awatch ", 0) == 0) { // awatch <addr>    → (gdb) stop just before a load or store touches addr
        uint64_t a;
        try { a = stoull(cmd.substr(7), nullptr, 0); }
        catch (...) { cerr << "bad mem\n"; return STAY; }
        if (a >= DMEM_BYTES) { cerr << "bad mem\n"; return STAY; }
        awatch_mem = (uint32_t)a;
        step = false;
        return RUN;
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
    else if (cmd == "bt") {     // "bt" → backtrace (gdb), live: pc = the instr Enter runs next
        cerr << flush;
        CallStack::print(stderr, callstack.f, pc);
    }
    else if (cmd == "h" || cmd == "help") print_help(cerr);    // "h"  → help docs
    else if (cmd.rfind("Who are you? ", 0) == 0) cerr << "Who are you?\n";
    else { cerr << "unknown command\n"; return UNKNOWN; }
    return STAY;
}

void Debugger::check_break(const Decoded &d) {  // check_break for until pc, until mem (spike), watch, awatch (gdb)
    // Ctrl-C during a run: stop before the next instruction
    if (interrupted) { interrupted = 0; step = true; cerr << "\n"; }    // newline after the echoed ^C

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

// ---- prompt: terminal = two pages (key_loop), else plain getline (line_loop) ----

bool Debugger::prompt(const Decoded &d) {
    install_handlers();
    if (!isatty(0) || !isatty(2)) return line_loop(d);
    return key_loop(&d);
}

void Debugger::finish() {               // program halted: keep the screens until q / quit
    if (quit || !isatty(0) || !isatty(2)) return;
    key_loop(nullptr);
}

bool Debugger::line_loop(const Decoded &d) {
    string cmd;
    cerr << pc << ":\t"; print_instr(cerr, d, pc);   // pc:     <curr_instr>
    while (true) {
        cerr << "(sim) ";                               // prompt on stderr: keeps the trace on stdout clean
        if (!getline(cin, cmd)) { quit = true; return false; }   // end of input → quit
        int r = command(cmd);
        if (r == RUN) return true;
        if (r == QUIT) { quit = true; return false; }
    }
}

void Debugger::show_tui(bool on) {
    if (on) cerr << "\x1b[?1049h\x1b[?1000h\x1b[?1006h\x1b[?7l";   // alternate screen + click reports, no line wrap
    else    cerr << "\x1b[?7h\x1b[?1000l\x1b[?1006l\x1b[?1049l";   // back: the CLI's text returns
    alt_on = on;
    cerr << flush;
}

void Debugger::page(bool tui, const Decoded *next) {  // switch to the TUI / back to the CLI
    if (tui == on_tui) { if (tui) redraw(next); else cli_prompt(); return; }
    on_tui = tui;
    show_tui(tui);
    if (tui) redraw(next); else cli_prompt();
}

void Debugger::cli_prompt() {       // reprint the line, then put the cursor back at cur
    cerr << "\r\x1b[K(sim) " << buf;
    if (cur < buf.size()) cerr << "\x1b[" << buf.size() - cur << "D";
    cerr << flush;
}

// emacs-style line editing on buf (readline / linenoise default keys); true = key was an edit
constexpr int ESC_KEY = 256;      // edit_key(ESC_KEY + read_esc()) = escape-sequence keys, apart from typed chars
static bool is_word(char c) { return isalnum((unsigned char)c) || c == '_'; }
bool Debugger::edit_key(int k) {
    size_t n = buf.size(), i;
    switch (k) {
    case 1:  case ESC_KEY + 'H': cur = 0; return true;          // Ctrl-A, Home: line start
    case 5:  case ESC_KEY + 'F': cur = n; return true;          // Ctrl-E, End: line end
    case 2:  if (cur > 0) cur--; return true;                   // Ctrl-B: one char left
    case 6:  if (cur < n) cur++; return true;                   // Ctrl-F: one char right
    case ESC_KEY + 'b':                                         // Alt-b: word left
        while (cur > 0 && !is_word(buf[cur - 1])) cur--;
        while (cur > 0 && is_word(buf[cur - 1])) cur--;
        return true;
    case ESC_KEY + 'f':                                         // Alt-f: word right
        while (cur < n && !is_word(buf[cur])) cur++;
        while (cur < n && is_word(buf[cur])) cur++;
        return true;
    case 127: case 8:                                           // Backspace, Ctrl-H: delete left
        if (cur > 0) buf.erase(--cur, 1);
        return true;
    case 4:  case ESC_KEY + 'X': if (cur < n) buf.erase(cur, 1); return true;   // Ctrl-D, Delete: delete under cursor (never quits)
    case 11: yank = buf.substr(cur); buf.erase(cur); return true;   // Ctrl-K: cut to line end
    case 21: yank = buf.substr(0, cur); buf.erase(0, cur); cur = 0; return true;   // Ctrl-U: cut to line start
    case 23:                                                    // Ctrl-W: cut the word left (up to a space)
        i = cur;
        while (i > 0 && buf[i - 1] == ' ') i--;
        while (i > 0 && buf[i - 1] != ' ') i--;
        yank = buf.substr(i, cur - i); buf.erase(i, cur - i); cur = i;
        return true;
    case ESC_KEY + 'w':                                         // Alt-Backspace: cut the word left (letters / digits / _)
        i = cur;
        while (i > 0 && !is_word(buf[i - 1])) i--;
        while (i > 0 && is_word(buf[i - 1])) i--;
        yank = buf.substr(i, cur - i); buf.erase(i, cur - i); cur = i;
        return true;
    case ESC_KEY + 'd':                                         // Alt-d: cut the word right
        i = cur;
        while (i < n && !is_word(buf[i])) i++;
        while (i < n && is_word(buf[i])) i++;
        yank = buf.substr(cur, i - cur); buf.erase(cur, i - cur);
        return true;
    case 25: buf.insert(cur, yank); cur += yank.size(); return true;   // Ctrl-Y: paste the last cut
    case 20:                                                    // Ctrl-T: swap the two chars before the cursor
        if (n >= 2 && cur > 0) {
            if (cur == n) cur--;
            std::swap(buf[cur - 1], buf[cur]);
            cur++;
        }
        return true;
    }
    return false;
}

// ↑ / ↓, Ctrl-P / Ctrl-N (both pages): previous / next command, then the line being typed
void Debugger::history(bool prev) {
    if (prev) {
        if (cmd_pos == 0) return;
        if (cmd_pos == cmds.size()) draft = buf;
        buf = cmds[--cmd_pos];
    } else {
        if (cmd_pos >= cmds.size()) return;
        buf = ++cmd_pos == cmds.size() ? draft : cmds[cmd_pos];
    }
    cur = buf.size();
}

// we are always on the CLI (normal screen) when key_loop starts or returns
bool Debugger::key_loop(const Decoded *next) {
    if (next) { cerr << pc << ":\t"; print_instr(cerr, *next, pc); }   // pc:     <curr_instr>
    else cerr << "halted\n";
    view_live();
    raw(true);
    if (on_tui) { show_tui(true); redraw(next); } else cli_prompt();

    auto leave = [&](bool r) { raw(false); return r; };
    while (true) {
        unsigned char c;
        ssize_t n = read(0, &c, 1);
        if (n < 0 && errno == EINTR) {
            if (interrupted) {                          // Ctrl-C at the prompt: clear the typed text
                interrupted = 0;
                buf.clear(); cur = 0;
                if (on_tui) redraw(next); else { cerr << "^C\n"; cli_prompt(); }
            }
            if (resized) { resized = 0; if (on_tui) redraw(next); }   // terminal resized: redraw at the new size
            continue;
        }
        if (n <= 0) {                                   // stdin closed → quit (Ctrl-D does not quit: `q` / `quit`)
            if (on_tui) show_tui(false);
            cerr << "\n";
            quit = true;
            return leave(false);
        }
        if (c == 27) {
            int row = 0, k = read_esc(&row);
            if (k == 'T' || k == 'L') { page(k == 'T', next); continue; }   // Shift-→ / Shift-←: TUI / CLI
            if (k == 'C' || k == 'D') {                 // → / ←: cursor, both pages
                edit_key(k == 'C' ? 6 : 2);
                if (on_tui) redraw(next); else cli_prompt();
                continue;
            }
            else if (k == 'P' && on_tui) { if (!back()) status = "start of history"; redraw(next); }    // Shift-↑, wheel: marker up
            else if (k == 'N' && on_tui) { fwd(); redraw(next); }                                       // Shift-↓, wheel: marker down
            else if (k == 'A' || k == 'B') {            // ↑ / ↓: command history, both pages
                history(k == 'A');
                if (on_tui) redraw(next); else cli_prompt();
            }
            else if (k == 'K' && on_tui) {            // click on an executed row: jump the marker there
                int64_t idx = top + (row - 4);          // window starts at screen row 4
                if (row >= 4 && row < 4 + WIN && idx < (int64_t)total) {
                    while (mark > idx && back()) {}
                    while (mark < idx && fwd()) {}
                    redraw(next);
                }
            }
            else if (k && edit_key(ESC_KEY + k)) { if (on_tui) redraw(next); else cli_prompt(); }   // Home / End / Delete / Alt-b f d / Alt-Backspace
            continue;
        }
        if (c == 16 || c == 14) {                       // Ctrl-P / Ctrl-N: command history, both pages
            history(c == 16);
            if (on_tui) redraw(next); else cli_prompt();
            continue;
        }
        if (c == 12) {                                  // Ctrl-L: clear the CLI screen / redraw the TUI
            if (!on_tui) cerr << "\x1b[H\x1b[2J";
            if (on_tui) redraw(next); else cli_prompt();
            continue;
        }
        if (edit_key(c)) {                              // Ctrl-A E B F H D K U W Y T, Backspace
            if (on_tui) redraw(next); else cli_prompt();
            continue;
        }
        if (c == '\t' && on_tui) {                      // Tab: TUI view isa <-> plain
            view = view == InstrFmt::plain ? InstrFmt::clean : InstrFmt::plain;
            redraw(next);
            continue;
        }
        if (c >= 0xc0) {                                // UTF-8 char: Mac Option-b / f / d without Meta = ∫ / ƒ / ∂ (US / ABC layout)
            int k = option_key(c);
            if (k && edit_key(ESC_KEY + k)) { if (on_tui) redraw(next); else cli_prompt(); }
            continue;                                   // any other non-ASCII char: dropped
        }
        if (c >= 32 && c < 127) {                       // typed char goes in at the cursor
            buf.insert(cur++, 1, (char)c);
            if (on_tui) redraw(next);
            else if (cur == buf.size()) cerr << (char)c << flush;   // at the end: just echo it
            else cli_prompt();
            continue;
        }
        if (c != '\n' && c != '\r') continue;

        // Enter: the command runs on the CLI, so its output and the run's messages land there
        string cmd = buf;
        buf.clear(); cur = 0;
        if (!cmd.empty() && (cmds.empty() || cmds.back() != cmd)) cmds.push_back(cmd);   // history: skip empty + repeats
        cmd_pos = cmds.size();
        draft.clear();
        if (cmd == "tui" || cmd == "cli") {             // typed page switch: no run, nothing printed
            if (!on_tui) cerr << "\r\x1b[K";              // CLI: drop the "(sim) tui" line; the new prompt takes it
            page(cmd == "tui", next);
            continue;
        }
        if (on_tui && (cmd == "isa" || cmd == "plain")) {   // view switch: stay on the TUI
            view = cmd == "plain" ? InstrFmt::plain : InstrFmt::clean;
            redraw(next);
            continue;
        }
        if (on_tui) { show_tui(false); cerr << "\r\x1b[K(sim) " << cmd << "\n"; }
        else cerr << "\n";
        raw(false);
        int r = command(cmd);
        if (r == QUIT) { quit = true; return false; }
        if (r == RUN && next) return true;              // on_tui stays set: the next prompt reopens it
        raw(true);
        if (r == RUN) status = "program halted, q to quit";
        else if (r == UNKNOWN) status = "unknown command";
        else if (on_tui && !cmd.empty()) status = "'" + cmd + "' output is on the CLI (Shift-←)";
        if (on_tui) { show_tui(true); redraw(next); } else cli_prompt();
    }
}

// TUI:  line 1 "(sim) _", line 2 status, line 3 column header, lines 4-35 the window,
//       line 36 the next instruction (gray), line 37 blank, then the help text
void Debugger::redraw(const Decoded *next) {
    const int LEFT = 58;                // width of the instruction column
    char tmp[128];
    vector<string> lines;               // one string per screen row

    lines.push_back("(sim) " + buf);

    // status line
    string st;
    if (!next) st = "halted | ";
    if (total == 0) st += "live (nothing executed yet)";
    else if (mark == (int64_t)total - 1) st += "live";
    else { snprintf(tmp, sizeof tmp, "history -%lld / %llu", (long long)(total - 1 - mark), (unsigned long long)HIST); st += tmp; }
    st += view == InstrFmt::plain ? " | view: plain (Tab)" : " | view: isa (Tab)";
    if (!status.empty()) st += " | " + status;
    status.clear();
    lines.push_back(st);
    // call stack column right of the registers, only if the terminal is wide enough
    const int BT_COL = LEFT + 48;       // instruction column + two register columns (24 each)
    winsize ws;
    bool wide = ioctl(2, TIOCGWINSZ, &ws) != 0 || ws.ws_col >= BT_COL + 2 + 28;   // 28 = "#31 0x00000000 in 0x00000000"
    vector<string> bt;
    if (wide) {
        uint32_t cur;
        bt = CallStack::rows(stack_at(cur), cur);
        if ((int)bt.size() > WIN) {     // deepest frames don't fit: keep the innermost, say how many are cut
            size_t cut = bt.size() - (WIN - 1);
            bt.resize(WIN - 1);
            bt.push_back("+" + to_string(cut) + " more");
        }
    }
    string hd = " instr_num: pc          instr";
    if (wide) { hd.resize(BT_COL, ' '); hd += "  call stack"; }
    lines.push_back("\x1b[2m" + hd + "\x1b[0m");   // column header, lined up with the rows below

    const Rec *m = mark >= 0 ? &hist[mark % HIST] : nullptr;     // the marked record: its register is highlighted
    for (int i = 0; i < WIN; i++) {
        int64_t idx = top + i;
        string left, o;
        if (idx < (int64_t)total) {
            const Rec &r = hist[idx % HIST];
            snprintf(tmp, sizeof tmp, "%s%8lld: 0x%08x  ", idx == mark ? "> " : "  ", (long long)idx + 1, r.pc);
            left = tmp + asm_of(decode(r.instr), r.pc, view);
        }
        if ((int)left.size() < LEFT) left.resize(LEFT, ' '); else left.resize(LEFT);
        if (idx == mark) o += "\x1b[7m" + left + "\x1b[0m"; else o += left;

        for (int k = 0; k < 2; k++) {   // register table: rows 0-15 = x0..x31, rows 16-31 = f0..f31, two per row
            bool isf = i >= 16;
            int n = (isf ? i - 16 : i) * 2 + k;
            uint32_t v = isf ? vf[n] : vx[n];
            bool hit = m && m->reg_kind == (isf ? 'f' : 'x') && m->rd == n;
            char val[32];
            // a register has no sign; the instruction decides (blt / bltu). Plain view follows gdb:
            // pointers (ra, sp, gp, tp) stay hex, other x regs signed decimal, f regs float
            bool ptr = !isf && n >= 1 && n <= 4;
            if (view != InstrFmt::plain) snprintf(val, sizeof val, "0x%08x   ", v);   // 13 wide like plain: columns stay put on Tab
            else if (ptr) snprintf(val, sizeof val, "   0x%08x", v);                // plain: pointer, hex (13 wide)
            else if (!isf) snprintf(val, sizeof val, "%13d", (int32_t)v);        // plain: signed decimal
            else { float fv; memcpy(&fv, &v, 4); snprintf(val, sizeof val, "%13.7g", fv); }   // plain: float value
            snprintf(tmp, sizeof tmp, "  %c%-2d %-4s %s", isf ? 'f' : 'x', n, isf ? fname[n] : xname[n], val);   // "x10 a0": number matches the instr column
            o += hit ? string("\x1b[33m") + tmp + "\x1b[0m" : string(tmp);
        }
        if (i < (int)bt.size()) o += "  " + bt[i];
        lines.push_back(o);
    }

    // line 36: the instruction Enter will run (gray)
    string nx;
    if (next) {
        snprintf(tmp, sizeof tmp, "  %8llu: 0x%08x  ", (unsigned long long)total + 1, pc);
        nx = "\x1b[90m" + string(tmp) + asm_of(*next, pc, view) + "  (next)\x1b[0m";
    }
    lines.push_back(nx);

    // blank line, then the help text (dim), one item per line
    lines.push_back("");
    ostringstream h;
    print_help(h);
    string ht = h.str();
    for (size_t at = 0, nl; (nl = ht.find('\n', at)) != string::npos; at = nl + 1)
        lines.push_back("\x1b[2m" + ht.substr(at, nl - at) + "\x1b[0m");

    // print only the rows that fit: writing past the last row would scroll the screen,
    // moving "(sim) _" off the top and shifting click rows (help is cut first)
    size_t rows = ioctl(2, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 ? ws.ws_row : lines.size();
    if (lines.size() > rows && rows > 1) {      // last row tells the help goes on
        size_t more = lines.size() - rows + 1;
        lines.resize(rows - 1);
        lines.push_back("\x1b[2m-- " + to_string(more) + " more line" + (more > 1 ? "s" : "") +
                        ": `h` prints all help on the CLI (Shift-←), or zoom out (Cmd -) --\x1b[0m");      // dim like the help lines
    }
    else if (lines.size() > rows) lines.resize(rows);
    string o = "\x1b[?25l\x1b[H";      // hide cursor while drawing, go home
    for (size_t i = 0; i < lines.size(); i++)
        o += lines[i] + (i + 1 < lines.size() ? "\x1b[K\r\n" : "\x1b[K");
    o += "\x1b[J";
    snprintf(tmp, sizeof tmp, "\x1b[1;%zuH\x1b[?25h", 7 + cur);   // typing cursor back to "(sim) _"
    o += tmp;
    cerr << o << flush;
}

// ---- rollback history ----

static int store_bytes(Op op) {
    switch (op) {
    case Op::SB: return 1;
    case Op::SH: return 2;
    case Op::SW: case Op::FSW: return 4;
    default: return 0;
    }
}

// register file the instr writes: 'f', 'x', or 0 (stores, branches, system)
static char writes(Op op) {
    switch (op) {
    case Op::FADD: case Op::FSUB: case Op::FMUL: case Op::FDIV: case Op::FSQRT:
    case Op::FMIN: case Op::FMAX: case Op::FSGNJ: case Op::FSGNJN: case Op::FSGNJX:
    case Op::FLW:  case Op::FCVT_S_W: case Op::FMV_W_X:
        return 'f';
    case Op::SB: case Op::SH: case Op::SW: case Op::FSW:
    case Op::BEQ: case Op::BNE: case Op::BLT: case Op::BGE: case Op::BLTU: case Op::BGEU:
    case Op::FENCE: case Op::ECALL: case Op::EBREAK: case Op::INVALID:
        return 0;
    default:
        return 'x';     // loads, ALU, LUI/AUIPC, JAL/JALR, FEQ/FLT/FLE, FCVT_W_S, FMV_X_W
    }
}

void Debugger::before(const Decoded &d) {
    pre_x = reg[d.rd];
    pre_f = freg[d.rd];
    pre_bytes = 0;
    int n = store_bytes(d.op);
    uint32_t addr = reg[d.rs1] + d.imm;                 // same formula as execute()
    if (n && addr < 0xffff0000 && (uint64_t)addr + n <= DMEM_BYTES) {   // RAM only, not MMIO
        pre_addr = addr; pre_bytes = n; pre_old = 0;
        memcpy(&pre_old, dmem + addr, n);
    }
}

void Debugger::after(const Decoded &d, const ExecInfo &info) {
    Rec &r = hist[total % HIST];
    r = {};
    r.pc = info.pc; r.instr = d.instr; r.rd = d.rd;
    // which register the instr writes, by op (also when the value stays the same, so the TUI still marks it)
    char k = writes(d.op);
    if (k == 'x' && d.rd != 0) { r.reg_kind = 'x'; r.reg_old = pre_x; r.reg_new = reg[d.rd]; }
    if (k == 'f')              { r.reg_kind = 'f'; r.reg_old = pre_f; r.reg_new = freg[d.rd]; }
    if (pre_bytes) {
        r.mem_addr = pre_addr; r.mem_bytes = pre_bytes; r.mem_old = pre_old;
        memcpy(&r.mem_new, dmem + pre_addr, pre_bytes);
    }
    r.bt_op = callstack.last; r.bt_popped = callstack.popped;   // callstack.update ran just before
    total++;
}

static void set_view(uint32_t *vx, uint32_t *vf, const Rec &r, uint32_t v) {
    if (r.reg_kind == 'x') vx[r.rd] = v;
    if (r.reg_kind == 'f') vf[r.rd] = v;
}

void Debugger::view_live() {
    int64_t oldest = total > HIST ? total - HIST : 0;
    mark = (int64_t)total - 1;
    top = mark - WIN + 1 > oldest ? mark - WIN + 1 : oldest;
    memcpy(vx, reg, sizeof vx);
    memcpy(vf, freg, sizeof vf);
}

bool Debugger::back() {
    int64_t oldest = total > HIST ? total - HIST : 0;
    if (mark <= oldest) return false;
    const Rec &r = hist[mark % HIST];
    set_view(vx, vf, r, r.reg_old);
    mark--;
    if (mark < top) top = mark;                         // window scrolls up: -31..0 becomes -32..-1
    return true;
}

bool Debugger::fwd() {
    if (mark >= (int64_t)total - 1) return false;
    mark++;
    const Rec &r = hist[mark % HIST];
    set_view(vx, vf, r, r.reg_new);
    if (mark > top + WIN - 1) top = mark - WIN + 1;
    return true;
}

uint8_t Debugger::mem_at(uint32_t addr) const {
    uint8_t v = dmem[addr];
    for (int64_t i = (int64_t)total - 1; i > mark; i--) {   // newest store first, overlay old bytes
        const Rec &r = hist[i % HIST];
        if (r.mem_bytes && addr - r.mem_addr < r.mem_bytes)
            v = (uint8_t)(r.mem_old >> (8 * (addr - r.mem_addr)));
    }
    return v;
}

// like mem_at: start from the live stack, undo newest record first down to just after the marker
vector<Frame> Debugger::stack_at(uint32_t &cur_pc) const {
    vector<Frame> s = callstack.f;
    for (int64_t i = (int64_t)total - 1; i > mark; i--) {
        const Rec &r = hist[i % HIST];
        if (r.bt_op == RasOp::PUSH || r.bt_op == RasOp::POP_PUSH) s.pop_back();
        if (r.bt_op == RasOp::POP  || r.bt_op == RasOp::POP_PUSH) s.push_back(r.bt_popped);
    }
    // the instr after the marker = where the program stands at the marker (live: pc, next or faulting instr)
    cur_pc = mark < (int64_t)total - 1 ? hist[(mark + 1) % HIST].pc : pc;
    return s;
}
