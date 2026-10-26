#pragma once
#include "sim.hpp"

struct Branch{

    bool predict(const Decoded& d, uint32_t pc);
    void update(uint32_t pc, bool taken);
};