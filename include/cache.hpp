#pragma once

#include <bit>
#include <iostream>
#include <string>
#include <toml.hpp>
#include <vector>

#include "globals.hpp"
#include "traces.hpp"

enum evictionPolicies { LRU, FIFO };

struct CacheBlock {
    uint32_t tag;
    bool dirty;
    bool valid;
    int timestamp;
};

class cacheLevel {
   public:
    cacheLevel(const toml::table& cacheConfig);

    std::string getCacheLevel() const { return level; };
    std::vector<std::vector<CacheBlock>>& getCache() { return cacheSets; };

    void updateTimestamp(int instructionsSinceLastAccess);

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
};

class cacheHierarchy {
   public:
    cacheHierarchy(const toml::table& config);
    ~cacheHierarchy() = default;

    int setCacheBlock(int cacheLevel, uint32_t address, CacheBlock block);

    void updateBlockTimestamps(int instructionsSinceLastAccess) {
        for (auto& level : cacheLevels) {
            level.updateTimestamp(instructionsSinceLastAccess);
        }
    }

    void addCacheLevel(const toml::table& cacheConfig);
    std::vector<int> handleTrace(TraceOperation op, const std::string& address,
                                 int instructionsSinceLastAccess);

    const std::vector<cacheLevel>& getCacheLevels() const {
        return cacheLevels;
    }

   private:
    std::vector<cacheLevel> cacheLevels;
};