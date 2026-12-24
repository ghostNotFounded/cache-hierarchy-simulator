#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

struct CacheBlock;

struct AccessCtx {
    uint32_t pc = 0;
    uint64_t nextUse = UINT64_MAX;
};

class ReplacementPolicy {
   public:
    virtual ~ReplacementPolicy() = default;
    virtual void onAccess(uint32_t, uint32_t, const AccessCtx&) {}
    virtual void onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) = 0;
    virtual int victim(std::vector<CacheBlock>& set, const AccessCtx& ctx) = 0;
    virtual void onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) = 0;
    virtual void onEvict(std::vector<CacheBlock>&, int) {}
};

class OptPolicy : public ReplacementPolicy {
   public:
    void onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;
    int victim(std::vector<CacheBlock>& set, const AccessCtx& ctx) override;
    void onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;
};

class SrripPolicy : public ReplacementPolicy {
   public:
    static constexpr uint8_t maxRrpv = 3;
    void onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;
    int victim(std::vector<CacheBlock>& set, const AccessCtx& ctx) override;
    void onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;
};

class ShipPolicy : public SrripPolicy {
   public:
    ShipPolicy() : shct(1 << sigBits, 1) {}
    void onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;
    void onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;
    void onEvict(std::vector<CacheBlock>& set, int way) override;

   private:
    static constexpr int sigBits = 14;
    std::vector<uint8_t> shct;
};

class HawkeyePolicy : public ReplacementPolicy {
   public:
    HawkeyePolicy(int sets, int ways);
    void onAccess(uint32_t setIdx, uint32_t blockAddr, const AccessCtx& ctx) override;
    void onHit(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;
    int victim(std::vector<CacheBlock>& set, const AccessCtx& ctx) override;
    void onFill(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx) override;

   private:
    static constexpr uint8_t maxRrpv = 7;
    static constexpr int predBits = 13;
    static constexpr int maxSampledSets = 64;

    struct Sampler {
        uint64_t time = 0;
        std::vector<uint8_t> occupancy;
        std::unordered_map<uint32_t, std::pair<uint64_t, uint32_t>> history;
    };

    bool friendly(uint32_t pc) const;
    void train(uint32_t pc, bool optHit);
    void update(std::vector<CacheBlock>& set, int way, const AccessCtx& ctx, bool fill);

    int ways;
    int sampleStride;
    uint64_t historyLen;
    std::vector<uint8_t> predictor;
    std::unordered_map<uint32_t, Sampler> samplers;
};

uint32_t pcSignature(uint32_t pc, int bits);
