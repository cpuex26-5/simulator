#include "branch.hpp"

#define IS_LINK(r) ((r) == 1 || (r) == 5)     // x1 (ra) / x5 (t0): RISC-V link-register hint

// ---- setup ----

Branch::Branch(const TimingConfig& cfg)
    : enable(cfg.bp_enable), gshare(cfg.use_gshare), ras_enable(cfg.ras_enable),
      ghr_mask((1u << cfg.ghr_width) - 1), ras_depth(cfg.ras_depth), ras(cfg.ras_depth) {
    for (auto& c : pht) c = 1;      // 01 weakly not taken
}

// ---- decode side ----

// return = JALR that pops with imm 0; without RAS it is a plain JALR
BrKind Branch::classify(const Decoded& d) const {
    if (Op::BEQ <= d.op && d.op <= Op::BGEU) return BrKind::BRANCH;
    if (Op::FBEQ <= d.op && d.op <= Op::FBGE) return BrKind::BRANCH;
    if (d.op == Op::JAL) return BrKind::JAL;
    if (d.op != Op::JALR) return BrKind::NONE;

    // d.op == Op::JALR
    RasOp op = ras_op(d);
    bool pops = (op == RasOp::POP || op == RasOp::POP_PUSH);
    return (ras_enable && pops && d.imm == 0) ? BrKind::RETURN : BrKind::JALR;
}

RasOp Branch::ras_op(const Decoded& d) {
    if (d.op == Op::JAL) return IS_LINK(d.rd) ? RasOp::PUSH : RasOp::NONE;
    if (d.op != Op::JALR) return RasOp::NONE;

    // d.op == Op::JALR
    if (IS_LINK(d.rd)) return (IS_LINK(d.rs1) && d.rs1 != d.rd) ? RasOp::POP_PUSH : RasOp::PUSH;
    if (IS_LINK(d.rs1)) return RasOp::POP;
    return RasOp::NONE;
}

// ---- IF: predict next pc ----

Prediction Branch::predict(uint32_t pc, uint64_t fetch_cycle) {
    apply_pending(fetch_cycle);                 // EX writes done before this fetch

    uint32_t idx = (pc >> 2) & (BTB_ENTRIES - 1);
    uint32_t tag = pc >> (BTB_INDEX_BITS + 2);
    uint8_t pht_idx = (pc >> 2) & (PHT_ENTRIES - 1);
    if (gshare) pht_idx ^= ghr & ghr_mask;
    if (!enable) return {pc + 4, pht_idx, false};

    const BtbEntry& e = btb[idx];
    bool hit = e.valid && e.tag == tag;
    bool taken = hit && (e.kind != BrKind::BRANCH || pht[pht_idx] >= 2);   // counter MSB = taken
    if (!taken) return {pc + 4, pht_idx, hit};

    uint32_t t;
    if (e.kind == BrKind::RETURN && ras_enable && ras_top(t)) return {t, pht_idx, hit};     // return: RAS top
    return {e.target, pht_idx, hit};                                                        // else: BTB target
}

// ---- EX: resolve ----

void Branch::resolve(const Decoded& d, BrKind kind, const Prediction& p,
                     uint32_t pc, uint32_t next_pc, bool taken, uint64_t ex_end) {
    // stats (miss rule = timing.cpp)
    tick[(int)kind]++;
    if (!enable || kind == BrKind::JALR || p.next_pc != next_pc) misses[(int)kind]++;
    else hits[(int)kind]++;

    // BTB/PHT/GHR: written at EX, seen by fetches from ex_end (non-return JALR not learned)
    uint32_t target = (kind == BrKind::RETURN) ? next_pc : pc + d.imm;   // branch target even when not taken
    if (enable && kind != BrKind::JALR) pending.push_back({ex_end, pc, target, kind, taken, p.pht_idx});

    // RAS: in program order now (prediction sees older EX + ID ops)
    if (!ras_enable) return;
    switch (ras_op(d)) {
    case RasOp::PUSH:       ras_push(pc + 4);               break;
    case RasOp::POP:        ras_pop();                      break;
    case RasOp::POP_PUSH:   ras_pop(); ras_push(pc + 4);    break;
    case RasOp::NONE:                                       break;
    }
}

// ---- delayed learning ----

// visible = e[EX]: written at the clock edge after EX, so a fetch starting at e[EX] sees it
void Branch::apply_pending(uint64_t fetch_cycle) {
    while (!pending.empty() && pending.front().visible <= fetch_cycle) {
        learn(pending.front());
        pending.pop_front();
    }
}

void Branch::learn(const Pending& u) {
    if (u.kind == BrKind::BRANCH) {
        uint8_t& c = pht[u.pht_idx];
        if (u.taken && c < 3) c++;              // saturate at 11
        else if (!u.taken && c > 0) c--;        // saturate at 00
        if (gshare) ghr = ((ghr << 1) | u.taken) & ghr_mask;
    }
    uint32_t idx = (u.pc >> 2) & (BTB_ENTRIES - 1);
    btb[idx] = {true, u.pc >> (BTB_INDEX_BITS + 2), u.target, u.kind};
}

// ---- RAS ----

// full: overwrite oldest
void Branch::ras_push(uint32_t link) {
    ras[ras_sp] = link;
    ras_sp = (ras_sp + 1) % ras_depth;
    if (ras_count < ras_depth) ras_count++;
}

// empty: do nothing
bool Branch::ras_pop() {
    if (!ras_count) return false;
    ras_sp = (ras_sp + ras_depth - 1) % ras_depth;
    ras_count--;
    return true;
}

bool Branch::ras_top(uint32_t& out) const {
    if (!ras_count) return false;
    out = ras[(ras_sp + ras_depth - 1) % ras_depth];
    return true;
}
