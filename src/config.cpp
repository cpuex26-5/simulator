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
        uint64_t v;
        if (!(iss >> k >> setbase(0) >> v)) continue;   // setbase(0): accepts 20 or 0x80

        bool found_key = false;
        for (auto &[key, val] : keys) {
            if (k == key) { *val = static_cast<T>(v); found_key = true; break; }
        }
        if (!found_key) fprintf(stderr, "%s: unknown key '%s'\n", path, k.c_str());
    }
}

TimingConfig::TimingConfig() {
    load_config<uint64_t>(TIME_CONFIG_PATH, {
        {"lat_load", &lat_load}, {"lat_store", &lat_store}, {"lat_alu", &lat_alu},
        {"lat_fadd", &lat_fadd}, {"lat_fmul", &lat_fmul},
        {"lat_fdiv", &lat_fdiv}, {"lat_fsqrt", &lat_fsqrt},
        {"lat_fcmp", &lat_fcmp}, {"lat_fcvt", &lat_fcvt}, {"lat_fmv", &lat_fmv},
        {"miss_penalty", &miss_penalty}, {"branch_penalty", &branch_penalty}
    });
}

OptConfig::OptConfig() {
    load_config<bool>(OPT_CONFIG_PATH, {
        {"timing", &timing}, {"log", &log}, {"debug", &debug}
    });
}