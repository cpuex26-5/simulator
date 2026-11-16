#include <cstdint>
#include <getopt.h>
#include <stdlib.h>
#include <iostream>
#include <string>
#include "sim.hpp"
#include "loader.hpp"
#include "decode.hpp"
#include "execute.hpp"
#include "fpu.hpp"
#include "timing.hpp"
#include "log.hpp"
#include "debug.hpp"
#include "mmio.hpp"
using namespace std;

uint32_t imem[IMEM_WORDS];          // program instruction memory
uint8_t *dmem;                      // data: dmem = calloc(DMEM_BYTES, 1);
uint32_t reg[32], freg[32], pc;
bool halted;

static void usage(const char *prog, FILE *out) {
    fprintf(out,
        "Usage: %s [OPTIONS] FILE\n"
        "Run FILE in the simulator.\n"
        "\n"
        "Options:\n"
        "  -t, --timing       count cycle timing\n"
        "  -d, --debug        interactive debug mode\n"
        "  -l, --log[=FILE]   write trace to FILE, default to trace.log\n"
        "  -i, --input FILE   UART input (RX) from FILE, default: no input\n"
        "  -o, --output FILE  UART output (TX) to FILE, default: stdout (-d: <program>.out)\n"
        "  -h, --help         show this help and exit\n",
        prog);
}

int main(int argc, char **argv)
{
    Timing timing;
    Log log;
    OptConfig opt;              // default config in opt.cfg
    Debugger dbg;

    dmem = (uint8_t*) calloc(DMEM_BYTES, 1);

    // execution mode
    static struct option longopts[] = {
        // name     has_arg            flag  val
        {"timing",  no_argument,       NULL, 't'},
        {"debug",   no_argument,       NULL, 'd'},
        {"log",     optional_argument, NULL, 'l'},
        {"input",   required_argument, NULL, 'i'},
        {"output",  required_argument, NULL, 'o'},
        {"help",    no_argument,       NULL, 'h'},

        // {"fast",    no_argument,  &opt.mode,  1},
        // {"slow",    no_argument,  &opt.mode,  2},
        // --fast → mode = 1, --slow → mode = 2, last one wins  [if needed in future]

        {0, 0, 0, 0}    // end marker, required
    };

    int c;
    const char *logpath = "trace.log";
    const char *inpath = nullptr, *outpath = nullptr;   // nullptr = default (see usage)
    while ((c = getopt_long(argc, argv, "tdl::i:o:h", longopts, NULL)) != -1) {
        switch (c) {
        case 't': opt.timing = true; break;
        case 'd': opt.debug = true; break;
        case 'l': opt.log = true; logpath = optarg ? optarg : "trace.log"; break;
        case 'i': inpath = optarg; break;
        case 'o': outpath = optarg; break;
        case 'h': usage(argv[0], stdout); return 0;
        default:  usage(argv[0], stderr); return 1;     // '?' = unknown flag, error already printed
        }
    }
    if (optind >= argc) { usage(argv[0], stderr); return 1; }
    const char *path = argv[optind];        // first non-flag argument

    // debug mode: program output (UART TX) to <program>.out, so it never draws over the debug screen
    string outdefault;
    if (opt.debug && !outpath) {
        outdefault = path;
        size_t s = outdefault.find_last_of('/');
        if (s != string::npos) outdefault = outdefault.substr(s + 1);      // fib.bin, in the current dir
        size_t e = outdefault.find_last_of('.');
        if (e != string::npos && e > 0) outdefault = outdefault.substr(0, e);
        outdefault += ".out";                                               // fib.out
        outpath = outdefault.c_str();
    }

    // Open MMIO
    if (!mmio_init(inpath, outpath)) return 1;

    // program loader
    if (!loader(path)) return 1;

    // open log file
    if (opt.log) { log.f.open(logpath); if (!log.f) { perror(logpath); return 1; } }    // open logpath for log

    // main execution loop
    uint64_t instr_count = 0;
    while (!halted) { // loop: fetch -> decode -> debug -> execute -> stats -> log
        instr_count++;

        // fetch
        if (pc >> 2 >= IMEM_WORDS) { fprintf(stderr, "pc out of IMEM: 0x%08x\n", pc); break; }
        uint32_t inst = imem[pc >> 2];

        // decode
        Decoded d = decode(inst);

        // debug: break at a specified pc or mem (spike pc, gdb mem)
        // [ until pc <addr> ] [ watch <addr> ] [ awatch <addr> ]
        if (opt.debug) { dbg.check_break(d); if (dbg.step && !dbg.prompt(d)) break; }

        // execute
        if (opt.debug) dbg.before(d);           // rollback history: values before this instr changes them
        ExecInfo info = execute(d);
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
    double cache_hit_rate = opt.timing ? 100 * (double)timing.cache.hits / (double)timing.cache.tick : 0;

    cerr << "\n\n"
    "==== Stat Report ====\n" << left
    << setw(16) << "instr count" << instr_count << "\n"      // no miss branch counted
    << setw(16) << "cycle count" << timing.e[WB] << "\n"     // 0 if opt.timing is false
    << setw(16) << "cache rate" << timing.cache.hits << " / " << timing.cache.tick << " = " << cache_hit_rate << " %\n"
    ;
    // branch hit rate per kind (index = BrKind)
    const char *kind_name[5] = {"", "bp branch", "bp jal", "bp return", "bp jalr"};
    for (int k=1; k<5; k++) {
        uint64_t n = timing.branch.tick[k], h = timing.branch.hits[k];
        if (n) cerr << setw(16) << kind_name[k] << h << " / " << n << " = " << 100 * (double)h / (double)n << " %\n";
    }
}