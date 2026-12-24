#pragma once

#include <bit>
#include <iostream>
#include <memory>
#include <string>
#include <toml.hpp>
#include <vector>

#include "globals.hpp"
#include "replacement.hpp"
#include "traces.hpp"

enum evictionPolicies { LRU, FIFO, OPT, SRRIP, SHIP, HAWKEYE };

struct CacheBlock {
    uint32_t tag;
    bool dirty;
    bool valid;
    uint64_t timestamp;
    uint8_t rrpv = 0;
    bool reused = false;
    uint32_t signature = 0;
    uint64_t nextUse = UINT64_MAX;
};

class cacheLevel {
   public:
    cacheLevel(const toml::table& cacheConfig);

    std::string getCacheLevel() const { return level; };
    std::vector<std::vector<CacheBlock>>& getCache() { return cacheSets; };

    int getBlockOffsetBits() const { return blockOffsetBits; }
    int getSetIndexBits() const { return setIndexBits; }
    int getTagBits() const { return tagBits; }

    uint32_t getSetIndex(uint32_t address) const {
        return (address >> blockOffsetBits) & ((1ULL << setIndexBits) - 1);
    }

    uint32_t getTag(uint32_t address) const {
        return (address >> (blockOffsetBits + setIndexBits)) & ((1ULL << tagBits) - 1);
    }

    uint32_t getBlockBaseAddress(uint32_t setIndex, uint32_t tag) const {
        return (tag << (setIndexBits + blockOffsetBits)) | (setIndex << blockOffsetBits);
    }

    int getSetsInCache() const { return setsInCache; }
    int getBlocksPerSet() const { return blocksPerSet; }
    int getBytesPerBlock() const { return bytesPerBlock; }

    bool getWriteAllocate() const { return writeAllocate; }
    bool getWriteThrough() const { return writeThrough; }

    int getCycles() const { return cycles; }

    evictionPolicies getEvictionPolicy() const { return eviction; }
    ReplacementPolicy* getPolicy() const { return policy.get(); }

    void recordAccess(bool hit) { hit ? ++hits : ++misses; }
    uint64_t getHits() const { return hits; }
    uint64_t getMisses() const { return misses; }

   private:
    std::string level;
    std::vector<std::vector<CacheBlock>> cacheSets;

    int blockOffsetBits;
    int setIndexBits;
    int tagBits;

    int cycles;

    int setsInCache;
    int blocksPerSet;
    int bytesPerBlock;
    bool writeAllocate;
    bool writeThrough;
    evictionPolicies eviction;
    std::unique_ptr<ReplacementPolicy> policy;
    uint64_t hits = 0;
    uint64_t misses = 0;
};

class cacheHierarchy {
   public:
    cacheHierarchy(const toml::table& config);
    ~cacheHierarchy() = default;

    int setCacheBlock(int cacheLevel, uint32_t address, CacheBlock block);

    void addCacheLevel(const toml::table& cacheConfig);
    std::vector<int> handleTrace(TraceOperation op, uint32_t address,
                                 int instructionsSinceLastAccess, const AccessCtx& ctx);
    const cacheLevel& firstLevel(TraceOperation op) const {
        return op == TraceOperation::FETCH && l1i ? *l1i : cacheLevels.front();
    }
    bool needsFuture() const {
        return firstLevel(TraceOperation::READ).getEvictionPolicy() == OPT ||
               firstLevel(TraceOperation::FETCH).getEvictionPolicy() == OPT;
    }

    const std::vector<cacheLevel>& getCacheLevels() const {
        return cacheLevels;
    }
    std::vector<const cacheLevel*> getAllLevels() const {
        std::vector<const cacheLevel*> all;
        if (l1i) all.push_back(l1i.get());
        for (auto& l : cacheLevels) all.push_back(&l);
        return all;
    }

   private:
    std::vector<cacheLevel> cacheLevels;
    std::unique_ptr<cacheLevel> l1i;
    std::vector<cacheLevel*> path;
    uint64_t now = 0;
    AccessCtx ctx;
};