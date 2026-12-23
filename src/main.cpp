#include <cstdint>
#include <getopt.h>
#include <stdlib.h>
#include <iostream>
#include <utility>
#include <algorithm>
#include <vector>
#include <string>
#include <cstring>
#include <cerrno>
#include <cstdarg>
#include <chrono>
#include <iomanip>
#include <fstream>
#include <sys/stat.h>
#include "sim.hpp"
#include "loader.hpp"
#include "decode.hpp"
#include "execute.hpp"
#include "fpu.hpp"
#include "timing.hpp"
#include "log.hpp"
#include "debug.hpp"
#include "mmio.hpp"
#include "stat.hpp"
#include "callstack.hpp"
using namespace std;

uint32_t imem[IMEM_WORDS];          // program instruction memory
uint8_t *dmem;                      // data: dmem = calloc(DMEM_BYTES, 1);
uint32_t prog_bytes;                // program image size in bytes, set by loader
uint32_t reg[32], freg[32], pc;
bool halted;
bool abnormal;                      // set by fault() or a board-fail warning (RX overrun): sim exits with status 2
uint64_t instr_count;               // executed instructions (Stat Report)

// abnormal exit: print the error + backtrace to stderr, then halt with abnormal = true
void fault(const char *fmt, ...) {
    fflush(stdout);                 // program UART output sent before the fault prints first
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    CallStack::print(stderr, callstack.f, pc);     // pc = the faulting instr (pc stays at a fault)
    halted = true;
    abnormal = true;
}

static void usage(const char *prog, FILE *out) {
    fprintf(out,
        "Usage: %s [OPTIONS] FILE\n"
        "Run FILE in the simulator.\n"
        "\n"
        "Options:\n"
        "  --config FILE      read timing.cfg and opt.cfg keys from FILE, not from config/\n"
        "  -t, --timing[=SUB] count cycle timing; SUB: sort / nosort (per-instr count order,\n"
        "                     default: stat_sort in opt.cfg), e.g. -t=nosort\n"
        "  -d, --debug        interactive debug mode\n"
        "  -l, --log[=FILE]   write trace to FILE, default to trace.log\n"
        "  -i, --input FILE   UART input (RX) from FILE, default: no input\n"
        "                     converted like server.py -d: .sld/.txt -> 4-byte words, else raw\n"
        "                     0xaa comes from the boot loader: input is readable from the start\n"
        "  -o, --output FILE  UART output (TX) to FILE, default: stdout (-d: <program>.out)\n"
        "  -n, --max-instr N  stop after N instructions (infinite loop, huge trace.log), default: no limit\n"
        "  -j, --json[=FILE]  also write the Stat Report to FILE as JSON (timing keys need -t),\n"
        "                     default: <program>.json\n"
        "  -h, --help         show this help and exit\n",
        prog);
}

// <program> name + ext, in the current dir: test/fib.bin, ".out" -> fib.out
static string program_file(const char *path, const char *ext) {
    string name = path;
    size_t s = name.find_last_of('/');
    if (s != string::npos) name = name.substr(s + 1);      // fib.bin, in the current dir
    size_t e = name.find_last_of('.');
    if (e != string::npos && e > 0) name = name.substr(0, e);
    return name + ext;                                      // fib.out
}

int main(int argc, char **argv)
{
    auto wall_start = chrono::steady_clock::now();     // sim run time: main entry
    Log log;
    Debugger dbg;

    dmem = (uint8_t*) calloc(DMEM_BYTES, 1);

    // execution mode
    static struct option longopts[] = {
        // name     has_arg            flag  val
        {"timing",  optional_argument, NULL, 't'},
        {"debug",   no_argument,       NULL, 'd'},
        {"log",     optional_argument, NULL, 'l'},
        {"input",   required_argument, NULL, 'i'},
        {"output",  required_argument, NULL, 'o'},
        {"max-instr", required_argument, NULL, 'n'},
        {"json",    optional_argument, NULL, 'j'},
        {"help",    no_argument,       NULL, 'h'},
        {"config",  required_argument, NULL, 'c'},      // long only

        // {"fast",    no_argument,  &opt.mode,  1},
        // {"slow",    no_argument,  &opt.mode,  2},
        // --fast → mode = 1, --slow → mode = 2, last one wins  [if needed in future]

        {0, 0, 0, 0}    // end marker, required
    };

    int c;
    const char *logpath = "trace.log";
    const char *inpath = nullptr, *outpath = nullptr;   // nullptr = default (see usage)
    uint64_t max_instr = 0;                 // -n: 0 = no limit
    bool json = false;                      // -j given
    const char *jsonpath = nullptr;         // -j=FILE; nullptr = <program>.json
    const char *cfgpath = nullptr;          // --config FILE; nullptr = config/timing.cfg + config/opt.cfg
    bool t_flag = false, d_flag = false, l_flag = false;    // applied over the config file after the loop
    int sort_flag = -1;                     // -t=sort 1 / nosort 0, -1 = not given
    while ((c = getopt_long(argc, argv, "t::dl::i:o:n:j::h", longopts, NULL)) != -1) {
        switch (c) {
        case 't': {
            t_flag = true;
            if (!optarg) break;
            // suboptions, comma separated (getsubopt): -t=nosort, -tnosort, --timing=nosort
            char *const subopts[] = {(char *)"sort", (char *)"nosort", NULL};
            char *s = optarg + (optarg[0] == '='), *val;   // -t=x: short option keeps the '='
            while (*s) {
                string tok(s, strcspn(s, ","));         // for the error message
                switch (getsubopt(&s, subopts, &val)) {
                case 0:  sort_flag = 1; break;
                case 1:  sort_flag = 0; break;
                default: cerr << "unknown -t suboption: " << tok << "\n"; usage(argv[0], stderr); return 1;
                }
            }
            break;
        }
        case 'd': d_flag = true; break;
        case 'l': l_flag = true; logpath = optarg ? optarg : "trace.log"; break;
        case 'i': inpath = optarg; break;
        case 'o': outpath = optarg; break;
        case 'n': {
            char *e;
            errno = 0;
            max_instr = strtoull(optarg, &e, 10);
            if (errno == ERANGE) {                  // more than 2^64 - 1
                cerr << "-n too big: " << optarg << "\n"; usage(argv[0], stderr); return 1;
            }
            if (e == optarg || *e || optarg[0] == '-' || max_instr == 0) {
                cerr << "-n needs a positive integer: " << optarg << "\n"; usage(argv[0], stderr); return 1;
            }
            break;
        }
        case 'j': json = true; jsonpath = optarg ? optarg + (optarg[0] == '=') : nullptr; break;   // -j=x: short option keeps the '='

        case 'h': usage(argv[0], stdout); return 0;
        case 'c': cfgpath = optarg; break;
        default:  usage(argv[0], stderr); return 1;     // '?' = unknown flag, error already printed
        }
    }
    if (optind >= argc) { usage(argv[0], stderr); return 1; }
    const char *path = argv[optind];        // first non-flag argument

    // --config FILE must be a readable regular file (it is read twice); the default files may be missing
    struct stat st;
    if (cfgpath && !(stat(cfgpath, &st) == 0 && S_ISREG(st.st_mode) && ifstream(cfgpath))) {
        cerr << "cannot open config file: " << cfgpath << "\n"; return 1;
    }
    Timing timing(cfgpath);
    OptConfig opt(cfgpath);     // default config in opt.cfg
    opt.timing |= t_flag;       // command-line flags override the config file
    opt.debug  |= d_flag;
    opt.log    |= l_flag;
    if (sort_flag >= 0) opt.stat_sort = sort_flag;

    // debug mode: program output (UART TX) to <program>.out, so it never draws over the debug screen
    string outdefault = program_file(path, ".out");
    if (opt.debug && !outpath) outpath = outdefault.c_str();

    // -j without FILE: Stat Report JSON to <program>.json
    string jsondefault = program_file(path, ".json");
    if (json && !jsonpath) jsonpath = jsondefault.c_str();

    // Open MMIO
    if (!mmio_init(inpath, outpath)) return 1;
    if (opt.timing && inpath) timing.loader_aa();

    // program loader
    if (!loader(path)) return 1;

    // decode
    vector<Decoded> decoded(IMEM_WORDS);
    for (uint32_t i = 0; i < IMEM_WORDS; i++) decoded[i] = decode(imem[i]);

    // open log file
    if (opt.log) { log.f.open(logpath); if (!log.f) { perror(logpath); return 1; } }    // open logpath for log

    // main execution loop
    while (!halted) { // loop: fetch (decoded) -> debug -> execute -> stats -> log
        if (max_instr && instr_count >= max_instr) {    // -n limit reached
            fault("max instr count %llu reached (pc=0x%08x), halting\n", (unsigned long long)max_instr, pc);
            break;
        }

        // fetch
        if (pc >> 2 >= IMEM_WORDS) { fault("pc out of IMEM: 0x%08x\n", pc); break; }
        const Decoded &d = decoded[pc >> 2];
        instr_count++;                  // count only fetched instrs (pc out of IMEM is not one)

        // debug: break at a specified pc or mem (spike pc, gdb mem)
        // [ until pc <addr> ] [ watch <addr> ] [ awatch <addr> ]
        if (opt.debug) { dbg.check_break(d); if (dbg.step && !dbg.prompt(d)) break; }

        // execute
        if (opt.debug) dbg.before(d);           // rollback history: values before this instr changes them
        ExecInfo info = execute(d);
        callstack.update(d, info);              // backtrace: jal/jalr call or return (debug view only)
        if (opt.debug) dbg.after(d, info);

        // stats count: cycle, cache hit rate
        if (opt.timing) timing.account(d, info);

        // log all execution (instruction and memory write) to specified path in [--log[=PATH]]
        if (opt.log) log.commit(d, info, timing.b);
    }

    // debug: program halted, keep the debug screens until q
    if (opt.debug) dbg.finish();

    // Close MMIO
    mmio_close();

    // ---- Stat Report ----
    const Timing *t = opt.timing ? &timing : nullptr;     // timing stats exist only with -t
    stat_print(t, opt.stat_sort);
    if (jsonpath && !stat_json(jsonpath, t, opt.stat_sort)) return 1;

    // sim run time: main exit, then the options in effect that change it (opt.cfg defaults + flags):
    // -t timing model, -d debug screens (time includes the wait), -l trace writes, -i input (run length), -n instr limit
    double wall_sec = chrono::duration<double>(chrono::steady_clock::now() - wall_start).count();
    cerr << "\n"
         << left << setw(16) << "sim run time" << fixed << setprecision(3) << wall_sec << " s  ("
         << defaultfloat << setprecision(6);
    string opts;
    if (opt.timing)  opts += " -t";
    if (opt.debug)   opts += " -d";
    if (opt.log)     opts += " -l";
    if (inpath)      opts += string(" -i ") + inpath;
    if (max_instr)   opts += " -n " + to_string(max_instr);
    cerr << (opts.empty() ? "no options" : opts.substr(1)) << ")\n";
    // sim run time    0.011 s  (-t -i contest.sld)
    
    return abnormal ? 2 : 0;   // 0 normal halt, 1 usage / setup error, 2 runtime fault
}
