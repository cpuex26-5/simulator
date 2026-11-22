#include "config.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <iomanip>
#include <initializer_list>
#include <utility>
using namespace std;

template <class T>
static void load_config(const char *path, initializer_list<pair<const char*, T*>> keys) {
    ifstream in(path);
    if (!in) { fprintf(stderr, "%s not found, using defaults\n", path); return; }

    string line;
    while (getline(in, line)) {
        // strip comment & use istringstream to parse key & value
        istringstream iss(line.substr(0, line.find('#')));
        string k;
        if (!(iss >> k)) continue;      // blank or comment-only line

        uint64_t v;
        string junk;
        if (!(iss >> setbase(0) >> v) || (iss >> junk)) {      // setbase(0): accepts 20 or 0x80
            fprintf(stderr, "%s: bad value for '%s'\n", path, k.c_str());   // parse failed error line
            continue;
        }

        bool found_key = false;
        for (auto &[key, val] : keys) {
            if (k == key) { *val = static_cast<T>(v); found_key = true; break; }
        }
        if (!found_key) fprintf(stderr, "%s: unknown key '%s'\n", path, k.c_str());
    }
}

TimingConfig::TimingConfig() {
    load_config<uint64_t>(TIME_CONFIG_PATH, {
        {"lat_IF", &lat_IF}, {"lat_ID", &lat_ID}, {"lat_alu", &lat_alu},
        {"lat_mem", &lat_mem}, {"lat_WB", &lat_WB},
        {"lat_fadd", &lat_fadd}, {"lat_fmul", &lat_fmul},
        {"lat_fdiv", &lat_fdiv}, {"lat_fsqrt", &lat_fsqrt},
        {"lat_fcmp", &lat_fcmp}, {"lat_fcvt", &lat_fcvt}, {"lat_fmv", &lat_fmv},
        {"lat_fsgnj", &lat_fsgnj},
        {"lat_mmio", &lat_mmio}, {"uart_byte_cycles", &uart_byte_cycles}, {"uart_fifo", &uart_fifo},
        {"server_delay", &server_delay}, {"clk_mhz", &clk_mhz},
         {"miss_penalty", &miss_penalty}, {"forward", &forward},
        {"cache_ways", &cache_ways}, {"cache_offset_bits", &cache_offset_bits}, {"cache_index_bits", &cache_index_bits},
        {"bp_enable", &bp_enable}, {"use_gshare", &use_gshare}, {"ghr_width", &ghr_width},
        {"ras_enable", &ras_enable}, {"ras_depth", &ras_depth}
    });
}

OptConfig::OptConfig() {
    load_config<bool>(OPT_CONFIG_PATH, {
        {"timing", &timing}, {"log", &log}, {"debug", &debug}, {"stat_sort", &stat_sort}
    });
}