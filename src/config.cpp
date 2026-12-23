#include "config.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <iomanip>
#include <vector>
#include <utility>
using namespace std;

template <class V>
static bool has_key(const V &keys, const string &k) {
    for (auto &kv : keys) if (k == kv.first) return true;
    return false;
}

// every opt.cfg key (name, field)
static const vector<pair<const char*, bool OptConfig::*>> &opt_keys() {
    static const vector<pair<const char*, bool OptConfig::*>> k = {
        {"timing", &OptConfig::timing}, {"log", &OptConfig::log}, {"debug", &OptConfig::debug}, {"stat_sort", &OptConfig::stat_sort}
    };
    return k;
}

// skip(key) true = the key is left to the other reader of the same file (--config)
template <class T, class Skip>
static void load_config(const char *path, const vector<pair<const char*, T*>> &keys, Skip skip) {
    ifstream in(path);
    if (!in) { fprintf(stderr, "%s not found, using defaults\n", path); return; }

    string line;
    while (getline(in, line)) {
        // strip comment & use istringstream to parse key & value
        istringstream iss(line.substr(0, line.find('#')));
        string k;
        if (!(iss >> k)) continue;      // blank or comment-only line
        if (skip(k)) continue;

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

// --config FILE holds both kinds of keys: the timing reader skips option keys and warns unknown keys, the option reader takes only its own
TimingConfig::TimingConfig(const char *file) {
    vector<pair<const char*, uint64_t*>> fields;          // member pointer -> this object's field
    for (auto &[name, field] : keys()) fields.push_back({name, &(this->*field)});
    load_config<uint64_t>(file ? file : TIME_CONFIG_PATH, fields,
                          [file](const string &k) { return file && has_key(opt_keys(), k); });
}

OptConfig::OptConfig(const char *file) {
    vector<pair<const char*, bool*>> fields;              // member pointer -> this object's field
    for (auto &[name, field] : opt_keys()) fields.push_back({name, &(this->*field)});
    load_config<bool>(file ? file : OPT_CONFIG_PATH, fields,
                      [file, &fields](const string &k) { return file && !has_key(fields, k); });
}
