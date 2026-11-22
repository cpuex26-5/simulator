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
        "  -t, --timing[=SUB] count cycle timing; SUB: sort / nosort (per-instr count order,\n"
        "                     default: stat_sort in opt.cfg), e.g. -t=nosort\n"
        "  -d, --debug        interactive debug mode\n"
        "  -l, --log[=FILE]   write trace to FILE, default to trace.log\n"
        "  -i, --input FILE   UART input (RX) from FILE, default: no input\n"
        "                     converted like server.py -d: .sld/.txt -> 4-byte words, else raw\n"
        "                     program must send 0xaa first (server.py handshake)\n"
        "  -o, --output FILE  UART output (TX) to FILE, default: stdout (-d: <program>.out)\n"
        "  -n, --max-instr N  stop after N instructions (infinite loop, huge trace.log), default: no limit\n"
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
        {"timing",  optional_argument, NULL, 't'},
        {"debug",   no_argument,       NULL, 'd'},
        {"log",     optional_argument, NULL, 'l'},
        {"input",   required_argument, NULL, 'i'},
        {"output",  required_argument, NULL, 'o'},
        {"max-instr", required_argument, NULL, 'n'},
        {"help",    no_argument,       NULL, 'h'},

        // {"fast",    no_argument,  &opt.mode,  1},
        // {"slow",    no_argument,  &opt.mode,  2},
        // --fast → mode = 1, --slow → mode = 2, last one wins  [if needed in future]

        {0, 0, 0, 0}    // end marker, required
    };

    int c;
    const char *logpath = "trace.log";
    const char *inpath = nullptr, *outpath = nullptr;   // nullptr = default (see usage)
    uint64_t max_instr = 0;                 // -n: 0 = no limit
    while ((c = getopt_long(argc, argv, "t::dl::i:o:n:h", longopts, NULL)) != -1) {
        switch (c) {
        case 't': {
            opt.timing = true;
            if (!optarg) break;
            // suboptions, comma separated (getsubopt): -t=nosort, -tnosort, --timing=nosort
            char *const subopts[] = {(char *)"sort", (char *)"nosort", NULL};
            char *s = optarg + (optarg[0] == '='), *val;   // -t=x: short option keeps the '='
            while (*s) {
                string tok(s, strcspn(s, ","));         // for the error message
                switch (getsubopt(&s, subopts, &val)) {
                case 0:  opt.stat_sort = true;  break;
                case 1:  opt.stat_sort = false; break;
                default: cerr << "unknown -t suboption: " << tok << "\n"; usage(argv[0], stderr); return 1;
                }
            }
            break;
        }
        case 'd': opt.debug = true; break;
        case 'l': opt.log = true; logpath = optarg ? optarg : "trace.log"; break;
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
        if (max_instr && instr_count >= max_instr) {    // -n limit reached
            fprintf(stderr, "max instr count %llu reached (pc=0x%08x), halting\n", (unsigned long long)max_instr, pc);
            break;
        }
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
    cerr << "\n\n"
    "==== Stat Report ====\n" << left
    << setw(16) << "instr count" << instr_count << "\n";     // no miss branch counted

    if (opt.timing) {   // timing stats exist only with -t
        cerr << setw(16) << "cycle count" << timing.e[WB] << "\n";
        if (timing.tx_done) {   // the board run ends when the last TX byte is on the wire
            cerr << setw(16) << "UART drained" << timing.tx_done << "\n";
            if (timing.aa_seen) {   // server.py elapsed_time: first data byte sent .. last PPM byte received
                uint64_t clk = timing.tx_done - timing.aa_done - timing.cfg.server_delay;
                cerr << setw(16) << "server.py time" << clk << " (" << fixed << setprecision(4)
                     << (double)clk / ((double)timing.cfg.clk_mhz * 1e6) << " s @" << timing.cfg.clk_mhz << "MHz)\n"
                     << defaultfloat << setprecision(6);
            }
        }

        // hit rates, "/" lined up: width = digits of the largest total
        uint64_t most = timing.cache.tick;
        for (int k=1; k<5; k++) most = max(most, timing.branch.tick[k]);
        int w = (int)to_string(most).size();
        cerr << fixed << setprecision(2);       // percentages: 2 decimals
        auto rate = [&](const char *name, uint64_t h, uint64_t n) {
            cerr << setw(16) << name << right << setw(w) << h << " / " << setw(w) << n
                 << " = " << setw(6) << (n ? 100 * (double)h / (double)n : 0) << " %\n" << left;
            // cache rate      1664 / 1686 =  98.70 %
        };
        rate("cache rate", timing.cache.hits, timing.cache.tick);
        // branch hit rate per kind (index = BrKind)
        const char *kind_name[5] = {"", "bp branch", "bp jal", "bp return", "bp jalr"};
        for (int k=1; k<5; k++)
            if (timing.branch.tick[k]) rate(kind_name[k], timing.branch.hits[k], timing.branch.tick[k]);

        // per-instruction execution count, most executed first
        vector<pair<uint64_t, int>> cnt;        // (count, op)
        uint64_t sum = 0;
        for (int o = 0; o <= (int)Op::INVALID; o++)
            if (timing.instr_cnt[o]) { cnt.push_back({timing.instr_cnt[o], o}); sum += timing.instr_cnt[o]; }
        if (opt.stat_sort)                      // opt.cfg stat_sort 0: keep enum order
            sort(cnt.begin(), cnt.end(), [](auto &a, auto &b) {    // most executed first, ties in enum order
                return a.first != b.first ? a.first > b.first : a.second < b.second;
            });
        cerr << "\n---- per-instr count ----\n";
        for (auto &[n, o] : cnt) {
            cerr << setw(16) << op_name((Op)o) << right << setw(12) << n
                 << "  " << setw(6) << 100 * (double)n / (double)sum << " %\n" << left;
            // addi               1234   32.31 %
        }
    }
}