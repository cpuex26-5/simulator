#include "config.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <iomanip>
#include <vector>
#include <utility>
using namespace std;

template <class T>
static void load_config(const char *path, const vector<pair<const char*, T*>> &keys) {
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

// function-local static: built on first call, so safe even from a global TimingConfig's constructor
const vector<pair<const char*, uint64_t TimingConfig::*>> &TimingConfig::keys() {
    static const vector<pair<const char*, uint64_t TimingConfig::*>> k = {
        {"lat_IF", &TimingConfig::lat_IF}, {"lat_ID", &TimingConfig::lat_ID}, {"lat_alu", &TimingConfig::lat_alu},
        {"lat_mem", &TimingConfig::lat_mem}, {"lat_WB", &TimingConfig::lat_WB},
        {"lat_fadd", &TimingConfig::lat_fadd}, {"lat_fmul", &TimingConfig::lat_fmul},
        {"lat_fdiv", &TimingConfig::lat_fdiv}, {"lat_fsqrt", &TimingConfig::lat_fsqrt},
        {"lat_fcmp", &TimingConfig::lat_fcmp}, {"lat_fcvt", &TimingConfig::lat_fcvt}, {"lat_fmv", &TimingConfig::lat_fmv},
        {"lat_fsgnj", &TimingConfig::lat_fsgnj}, {"lat_floor", &TimingConfig::lat_floor}, {"lat_fbranch", &TimingConfig::lat_fbranch},
        {"lat_mmio", &TimingConfig::lat_mmio}, {"uart_byte_cycles", &TimingConfig::uart_byte_cycles}, {"uart_rx_fifo", &TimingConfig::uart_rx_fifo},
        {"uart_tx_fifo", &TimingConfig::uart_tx_fifo},
        {"server_delay", &TimingConfig::server_delay}, {"clk_mhz", &TimingConfig::clk_mhz},
        {"miss_penalty", &TimingConfig::miss_penalty}, {"refill_busy", &TimingConfig::refill_busy}, {"forward", &TimingConfig::forward}, {"load_forward", &TimingConfig::load_forward},
        {"cache_ways", &TimingConfig::cache_ways}, {"cache_offset_bits", &TimingConfig::cache_offset_bits}, {"cache_index_bits", &TimingConfig::cache_index_bits},
        {"bp_enable", &TimingConfig::bp_enable}, {"use_gshare", &TimingConfig::use_gshare}, {"ghr_width", &TimingConfig::ghr_width},
        {"ras_enable", &TimingConfig::ras_enable}, {"ras_depth", &TimingConfig::ras_depth}
    };
    return k;
}

TimingConfig::TimingConfig() {
    vector<pair<const char*, uint64_t*>> fields;          // member pointer -> this object's field
    for (auto &[name, field] : keys()) fields.push_back({name, &(this->*field)});
    load_config<uint64_t>(TIME_CONFIG_PATH, fields);
}

OptConfig::OptConfig() {
    load_config<bool>(OPT_CONFIG_PATH, {
        {"timing", &timing}, {"log", &log}, {"debug", &debug}, {"stat_sort", &stat_sort}
    });
}