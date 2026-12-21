#pragma once
#include "sim.hpp"
#include "config.hpp"
#include <deque>
#include <vector>

// Branch predictor: BTB + Bimodal/GShare PHT + RAS.
// IF : predict(pc) -> predicted NEXT pc (BTB hit + direction; return uses RAS top).
// EX : resolve(...) -> learning queued, visible from cycle e[EX] (BTB/PHT/GHR written at EX).
// RAS is not queued: read with older EX + ID ops already applied, so in-order update is exact.

#define BTB_INDEX_BITS  9       // index = pc[10:2]
#define BTB_ENTRIES     (1 << BTB_INDEX_BITS)   // 512, fixed
#define PHT_ENTRIES     256     // index = pc[9:2], fixed

enum class BrKind : uint8_t { NONE, BRANCH, JAL, RETURN, JALR };   // JALR = non-return JALR (never predicted)
enum class RasOp  : uint8_t { NONE, PUSH, POP, POP_PUSH };

struct Prediction {
    uint32_t next_pc;        // predicted next pc (pc + 4 when no prediction)
    uint8_t  pht_idx;        // PHT index used at IF (GShare: with GHR of fetch time); EX updates this same counter
    bool     btb_hit;
};

struct Branch {
    // ---- config (timing.cfg) ----
    bool     enable, gshare, ras_enable;
    uint32_t ghr_mask;       // (1 << ghr_width) - 1
    uint32_t ras_depth;

    // ---- BTB: direct-mapped, index pc[10:2], tag pc[31:11] ----
    struct BtbEntry { bool valid = false; uint32_t tag = 0, target = 0; BrKind kind = BrKind::NONE; };
    BtbEntry btb[BTB_ENTRIES];

    // ---- PHT: 2-bit saturating counters, reset 01 (weakly not taken) ----
    uint8_t pht[PHT_ENTRIES];

    // ---- GHR: last ghr_width resolved conditional-branch outcomes, newest in bit 0 ----
    uint32_t ghr = 0;

    // ---- RAS: ring buffer, full push overwrites oldest, empty pop does nothing ----
    std::vector<uint32_t> ras;
    uint32_t ras_sp = 0;     // next push slot (top = ras_sp - 1)
    uint32_t ras_count = 0;

    // ---- delayed learning (old state for in-flight fetches, new state once EX has written) ----
    struct Pending { uint64_t visible; uint32_t pc, target; BrKind kind; bool taken; uint8_t pht_idx; };
    std::deque<Pending> pending;   // pushed in program order; visible is non-decreasing

    // ---- stats, indexed by BrKind ----
    uint64_t tick[5] = {}, hits[5] = {}, misses[5] = {};   // same as Cache: tick = hits + misses

    explicit Branch(const TimingConfig& cfg);

    BrKind classify(const Decoded& d) const;                // BEQ..BGEU, FBEQ..FBGE / JAL / JALR return or not (RETURN needs RAS on)
    static RasOp  ras_op(const Decoded& d);                 // x1/x5 link-register hints

    Prediction predict(uint32_t pc, uint64_t fetch_cycle);  // apply pending with visible <= fetch_cycle, then look up
    void resolve(const Decoded& d, BrKind kind, const Prediction& p,
                 uint32_t pc, uint32_t next_pc, bool taken, uint64_t ex_end);   // queue learning + RAS op

private:
    void apply_pending(uint64_t fetch_cycle);
    void learn(const Pending& u);                           // BTB write, PHT +-1, GHR shift
    void ras_push(uint32_t link);
    bool ras_pop();
    bool ras_top(uint32_t& out) const;
};
