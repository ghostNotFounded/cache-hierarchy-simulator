#include "replacement.hpp"

#include <algorithm>

#include "cache.hpp"

uint32_t pcSignature(uint32_t pc, int bits) {
    return ((pc >> 2) * 0x9E3779B1u) >> (32 - bits);
}

void OptPolicy::onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) {
    set[way].nextUse = ctx.nextUse;
}

int OptPolicy::victim(std::vector<CacheBlock>& set, const AccessCtx&) {
    int v = 0;
    for (int i = 1; i < static_cast<int>(set.size()); ++i)
        if (set[i].nextUse > set[v].nextUse) v = i;
    return v;
}

void OptPolicy::onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) {
    set[way].nextUse = ctx.nextUse;
}

void SrripPolicy::onHit(std::vector<CacheBlock>& set, int way, const AccessCtx&) {
    set[way].rrpv = 0;
}

int SrripPolicy::victim(std::vector<CacheBlock>& set, const AccessCtx&) {
    for (;;) {
        for (int i = 0; i < static_cast<int>(set.size()); ++i)
            if (set[i].rrpv >= maxRrpv) return i;
        for (auto& b : set) ++b.rrpv;
    }
}

void SrripPolicy::onFill(std::vector<CacheBlock>& set, int way, const AccessCtx&) {
    set[way].rrpv = maxRrpv - 1;
}

void ShipPolicy::onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) {
    SrripPolicy::onHit(set, way, ctx);
    set[way].reused = true;
    auto& c = shct[set[way].signature];
    if (c < 7) ++c;
}

void ShipPolicy::onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) {
    auto& b = set[way];
    b.signature = pcSignature(ctx.pc, sigBits);
    b.reused = false;
    b.rrpv = shct[b.signature] == 0 ? maxRrpv : maxRrpv - 1;
}

void ShipPolicy::onEvict(std::vector<CacheBlock>& set, int way) {
    auto& b = set[way];
    if (!b.reused && shct[b.signature] > 0) --shct[b.signature];
}

HawkeyePolicy::HawkeyePolicy(int sets, int ways)
    : ways(ways),
      sampleStride(std::max(1, sets / maxSampledSets)),
      historyLen(8ull * ways),
      predictor(1 << predBits, 4) {}

bool HawkeyePolicy::friendly(uint32_t pc) const {
    return predictor[pcSignature(pc, predBits)] >= 4;
}

void HawkeyePolicy::train(uint32_t pc, bool optHit) {
    auto& c = predictor[pcSignature(pc, predBits)];
    if (optHit && c < 7) ++c;
    if (!optHit && c > 0) --c;
}

void HawkeyePolicy::onAccess(uint32_t setIdx, uint32_t blockAddr, const AccessCtx& ctx) {
    if (setIdx % sampleStride != 0) return;
    auto& s = samplers[setIdx];
    if (s.occupancy.empty()) s.occupancy.assign(historyLen, 0);

    uint64_t now = s.time++;
    s.occupancy[now % historyLen] = 0;

    auto it = s.history.find(blockAddr);
    if (it != s.history.end()) {
        auto [last, lastPc] = it->second;
        bool optHit = false;
        if (now - last < historyLen) {
            optHit = true;
            for (uint64_t t = last; t < now; ++t)
                if (s.occupancy[t % historyLen] >= ways) { optHit = false; break; }
            if (optHit)
                for (uint64_t t = last; t < now; ++t) ++s.occupancy[t % historyLen];
        }
        train(lastPc, optHit);
    }
    s.history[blockAddr] = {now, ctx.pc};
}

void HawkeyePolicy::update(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx, bool fill) {
    set[way].signature = ctx.pc;
    if (!friendly(ctx.pc)) {
        set[way].rrpv = maxRrpv;
        return;
    }
    if (fill)
        for (int i = 0; i < static_cast<int>(set.size()); ++i)
            if (i != way && set[i].rrpv < maxRrpv - 1) ++set[i].rrpv;
    set[way].rrpv = 0;
}

void HawkeyePolicy::onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) {
    update(set, way, ctx, false);
}

void HawkeyePolicy::onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) {
    update(set, way, ctx, true);
}

int HawkeyePolicy::victim(std::vector<CacheBlock>& set, const AccessCtx&) {
    int v = 0;
    for (int i = 0; i < static_cast<int>(set.size()); ++i) {
        if (set[i].rrpv == maxRrpv) return i;
        if (set[i].rrpv > set[v].rrpv) v = i;
    }
    train(set[v].signature, false);
    return v;
}
