#include "stat.hpp"
#include "log.hpp"
#include <cstdio>
#include <iostream>
#include <iomanip>
#include <fstream>
#include <string>
#include <vector>
#include <utility>
#include <algorithm>
using namespace std;

// ---- shared by text and JSON ----

static const char *KIND_NAME[5] = {"", "branch", "jal", "return", "jalr"};    // index = BrKind

static double percent(uint64_t h, uint64_t n) { return n ? 100 * (double)h / (double)n : 0; }

// server.py -p program send: 4-byte length + program file, back to back on the wire
static uint64_t send_clk(const Timing &t) { return (4 + (uint64_t)prog_bytes) * t.cfg.uart_byte_cycles; }
// server.py elapsed_time: program send start .. last PPM byte received
// program starts right after its last byte (boot loader time ignored), so add the send to UART drained
static uint64_t server_clk(const Timing &t) { return send_clk(t) + t.tx_done; }
static double server_sec(const Timing &t) { return (double)server_clk(t) / ((double)t.cfg.clk_mhz * 1e6); }

// per-instruction execution count (count, op), most executed first unless !sort
static vector<pair<uint64_t, int>> instr_counts(const Timing &t, bool sort_it) {
    vector<pair<uint64_t, int>> cnt;
    for (int o = 0; o <= (int)Op::INVALID; o++)
        if (t.instr_cnt[o]) cnt.push_back({t.instr_cnt[o], o});
    if (sort_it)                            // opt.cfg stat_sort 0: keep enum order
        sort(cnt.begin(), cnt.end(), [](auto &a, auto &b) {    // most executed first, ties in enum order
            return a.first != b.first ? a.first > b.first : a.second < b.second;
        });
    return cnt;
}

// ---- text, stderr ----

void stat_print(const Timing *timing, bool sort_it) {
    cerr << "\n\n"
    "==== Stat Report ====\n" << left
    << setw(16) << "instr count" << instr_count << "\n";     // no miss branch counted
    if (!timing) return;                    // timing stats exist only with -t
    const Timing &t = *timing;

    cerr << setw(16) << "cycle count" << t.e[WB] << "\n";
    if (t.tx_done) {   // the board run ends when the last TX byte is on the wire
        cerr << setw(16) << "UART drained" << t.tx_done << "\n";
        if (t.aa_seen)
            cerr << setw(16) << "program send" << send_clk(t) << "\n"
                 << setw(16) << "server.py time" << server_clk(t) << " (" << fixed << setprecision(4)
                 << server_sec(t) << " s @" << t.cfg.clk_mhz << "MHz)\n" << defaultfloat << setprecision(6);
    }

    // hit rates, "/" lined up: width = digits of the largest total
    uint64_t most = t.cache.tick;
    for (int k=1; k<5; k++) most = max(most, t.branch.tick[k]);
    int w = (int)to_string(most).size();
    cerr << fixed << setprecision(2);       // percentages: 2 decimals
    auto rate = [&](const string &name, uint64_t h, uint64_t n) {
        cerr << setw(16) << name << right << setw(w) << h << " / " << setw(w) << n
             << " = " << setw(6) << percent(h, n) << " %\n" << left;
        // cache rate      1664 / 1686 =  98.70 %
    };
    rate("cache rate", t.cache.hits, t.cache.tick);
    for (int k=1; k<5; k++)                 // branch hit rate per kind
        if (t.branch.tick[k]) rate(string("bp ") + KIND_NAME[k], t.branch.hits[k], t.branch.tick[k]);

    // per-instruction execution count
    auto cnt = instr_counts(t, sort_it);
    uint64_t sum = 0;
    for (auto &c : cnt) sum += c.first;
    cerr << "\n---- per-instr count ----\n";
    for (auto &[n, o] : cnt) {
        cerr << setw(16) << op_name((Op)o) << right << setw(12) << n
             << "  " << setw(6) << percent(n, sum) << " %\n" << left;
        // addi               1234   32.31 %
    }

    // timing.cfg keys in effect (file values, defaults for missing keys)
    cerr << "\n---- config ----\n";
    for (auto &[name, field] : TimingConfig::keys())
        cerr << setw(18) << name << t.cfg.*field << "\n";
        // miss_penalty      20
}

// ---- JSON, --json FILE ----
// Same numbers as the text report; keys missing when not measured (no -t, no UART TX, no 0xaa).
//   { "instr_count": N, "cycle_count": N, "uart_drained": N, "program_send": N,
//     "server_py_time": { "clk": N, "seconds": X, "clk_mhz": N },
//     "cache": { "hits": N, "total": N, "percent": X },
//     "branch": { "branch": {...}, "jal": {...}, "return": {...}, "jalr": {...} },   same fields as cache
//     "instr": { "lw": N, "addi": N, ... },                                           per-instr count, same order as text
//     "config": { "lat_IF": N, ... } }                                                timing.cfg keys in effect, timing.cfg order

bool stat_json(const char *path, const Timing *timing, bool sort_it) {
    ofstream f(path);
    if (!f) { perror(path); return false; }
    f << fixed;
    auto rate = [&](uint64_t h, uint64_t n) {
        f << "{\"hits\": " << h << ", \"total\": " << n << ", \"percent\": " << setprecision(2) << percent(h, n) << "}";
    };

    f << "{\n  \"instr_count\": " << instr_count;
    if (timing) {                           // timing stats exist only with -t
        const Timing &t = *timing;
        f << ",\n  \"cycle_count\": " << t.e[WB];
        if (t.tx_done) {
            f << ",\n  \"uart_drained\": " << t.tx_done;
            if (t.aa_seen)
                f << ",\n  \"program_send\": " << send_clk(t)
                  << ",\n  \"server_py_time\": {\"clk\": " << server_clk(t) << ", \"seconds\": " << setprecision(4)
                  << server_sec(t) << ", \"clk_mhz\": " << t.cfg.clk_mhz << "}";
        }
        f << ",\n  \"cache\": ";
        rate(t.cache.hits, t.cache.tick);
        f << ",\n  \"branch\": {";
        const char *sep = "";
        for (int k=1; k<5; k++)
            if (t.branch.tick[k]) { f << sep << "\n    \"" << KIND_NAME[k] << "\": "; rate(t.branch.hits[k], t.branch.tick[k]); sep = ","; }
        f << (*sep ? "\n  }" : "}");
        f << ",\n  \"instr\": {";
        sep = "";
        for (auto &[n, o] : instr_counts(t, sort_it)) { f << sep << "\n    \"" << op_name((Op)o) << "\": " << n; sep = ","; }
        f << (*sep ? "\n  }" : "}");
        f << ",\n  \"config\": {";
        sep = "";
        for (auto &[name, field] : TimingConfig::keys()) { f << sep << "\n    \"" << name << "\": " << t.cfg.*field; sep = ","; }
        f << "\n  }";
    }
    f << "\n}\n";
    f.close();
    if (!f) { perror(path); return false; }
    return true;
}
