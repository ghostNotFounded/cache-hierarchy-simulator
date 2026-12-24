#include "cache.hpp"

#include <algorithm>

cacheHierarchy::cacheHierarchy(const toml::table& config) {
    for (int levelNum = 1;; ++levelNum) {
        std::string section = "L" + std::to_string(levelNum);
        auto* table = config[section].as_table();

        if (!table) {
            if (levelNum == 1) {
                throw std::runtime_error(
                    "Configuration Error: L1 cache configuration is missing.");
            }

            std::string nextSection = "L" + std::to_string(levelNum + 1);
            if (config[nextSection]) {
                throw std::runtime_error(
                    "Configuration Error: Found '" + nextSection + "' but '" +
                    section + "' is missing. Cache levels must be contiguous.");
            }
            break;
        }

        addCacheLevel(*table);
        if (levelNum > 1 && cacheLevels.back().getEvictionPolicy() == OPT)
            throw std::runtime_error("Configuration Error [" + section +
                                     ".eviction]: OPT is only supported at L1.");
    }

    if (auto* table = config["L1I"].as_table()) l1i = std::make_unique<cacheLevel>(*table);
}

void cacheHierarchy::addCacheLevel(const toml::table& cacheConfig) {
    cacheLevels.emplace_back(cacheConfig);
}

std::vector<int> cacheHierarchy::handleTrace(TraceOperation op,
                                             uint32_t address,
                                             int instructionsSinceLastAccess,
                                             const AccessCtx& accessCtx) {
    (void)instructionsSinceLastAccess;
    ctx = accessCtx;
    ++now;

    path.clear();
    path.push_back(op == TraceOperation::FETCH && l1i ? l1i.get() : &cacheLevels.front());
    for (size_t i = 1; i < cacheLevels.size(); ++i) path.push_back(&cacheLevels[i]);

    bool isWrite = op == TraceOperation::WRITE;
    bool found = false;
    int cycles = 0;
    size_t hitLevelIdx = 0;

    for (size_t i = 0; i < path.size(); ++i) {
        auto& level = *path[i];
        uint32_t index = level.getSetIndex(address);
        uint32_t tag = level.getTag(address);

        auto& set = level.getCache()[index];
        auto* policy = level.getPolicy();
        if (policy) policy->onAccess(index, address >> level.getBlockOffsetBits(), ctx);
        for (size_t way = 0; way < set.size(); ++way) {
            auto& block = set[way];
            if (block.valid && block.tag == tag) {
                found = true;
                hitLevelIdx = i;
                if (isWrite && !level.getWriteThrough()) {
                    block.dirty = true;
                }
                if (level.getEvictionPolicy() == LRU) {
                    block.timestamp = now;
                }
                if (policy) policy->onHit(set, static_cast<int>(way), ctx);
                break;
            }
        }

        level.recordAccess(found);
        cycles += level.getCycles();
        if (found) break;
    }

    if (found) {
        // If hit in a lower level (e.g. L2), promote to upper levels (L1 .. hitLevelIdx - 1)
        if (hitLevelIdx > 0) {
            CacheBlock promotedBlock = {0, isWrite && !path[0]->getWriteThrough(), true, 0};
            for (size_t i = 0; i < hitLevelIdx; ++i) {
                cycles += setCacheBlock(static_cast<int>(i), address,
                                        promotedBlock);
            }
        }

        // If Write-Through and operation is WRITE, propagate write to Main Memory
        if (isWrite && path[hitLevelIdx]->getWriteThrough()) {
            int bytesPerBlock = path[hitLevelIdx]->getBytesPerBlock();
            cycles += (bytesPerBlock / 4) * processorCyclesForMM;
        }
    } else {
        // MISS at all levels
        bool writeAllocate = path.front()->getWriteAllocate();
        int bytesPerBlock = path.front()->getBytesPerBlock();
        int chunksToTransfer = bytesPerBlock / 4;

        if (!isWrite || writeAllocate) {
            // Fetch block from Main Memory into every level (non-inclusive, fill on miss)
            cycles += chunksToTransfer * processorCyclesForMM;

            for (size_t i = path.size(); i-- > 1;) {
                cycles += setCacheBlock(static_cast<int>(i), address, {0, false, true, 0});
            }

            bool isDirty = isWrite && !path.front()->getWriteThrough();
            cycles += setCacheBlock(0, address, {0, isDirty, true, 0});

            // If WRITE and Write-Through, also add write to MM cycle cost
            if (isWrite && path.front()->getWriteThrough()) {
                cycles += chunksToTransfer * processorCyclesForMM;
            }
        } else {
            // Write Miss with No-Write-Allocate: write directly to MM, do not allocate in cache
            cycles += chunksToTransfer * processorCyclesForMM;
        }
    }

    bool isRead = !isWrite;
    return {isRead,              // Load operation (fetches count as loads)
            isWrite,             // Store operation
            found && isRead,     // Load hit
            !found && isRead,    // Load miss
            found && isWrite,    // Store hit
            !found && isWrite,   // Store miss
            cycles};
}

// Cache level class
cacheLevel::cacheLevel(const toml::table& cacheConfig) {
    level = cacheConfig["level"].value_or(std::string{"UNKNOWN"});
    cycles = cacheConfig["cycles"].value_or(1);

    setsInCache = cacheConfig["sets_in_cache"].value_or(0);
    if (setsInCache <= 0 ||
        !std::__has_single_bit(static_cast<unsigned>(setsInCache)))
        throw std::runtime_error(
            "Configuration Error [" + level +
            ".sets_in_cache]: expected a positive power of two.");

    blocksPerSet = cacheConfig["blocks_per_set"].value_or(0);
    if (blocksPerSet <= 0 ||
        !std::__has_single_bit(static_cast<unsigned>(blocksPerSet)))
        throw std::runtime_error(
            "Configuration Error [" + level +
            ".blocks_per_set]: expected a positive power of two.");

    bytesPerBlock = cacheConfig["bytes_per_block"].value_or(0);
    if (bytesPerBlock < 4 ||
        !std::__has_single_bit(static_cast<unsigned>(bytesPerBlock)))
        throw std::runtime_error(
            "Configuration Error [" + level +
            ".bytes_per_block]: expected a power of two >= 4.");

    writeAllocate = cacheConfig["write_allocate"].value_or(true);
    writeThrough = cacheConfig["write_through"].value_or(true);

    std::string evictionStr = cacheConfig["eviction"].value_or(std::string{});

    std::transform(evictionStr.begin(), evictionStr.end(), evictionStr.begin(), ::tolower);
    if (evictionStr == "lru")
        eviction = LRU;
    else if (evictionStr == "fifo")
        eviction = FIFO;
    else if (evictionStr == "opt")
        eviction = OPT;
    else if (evictionStr == "srrip")
        eviction = SRRIP;
    else if (evictionStr == "ship")
        eviction = SHIP;
    else if (evictionStr == "hawkeye")
        eviction = HAWKEYE;
    else
        throw std::runtime_error("Configuration Error [" + level +
                                 ".eviction]: expected 'lru', 'fifo', 'opt', 'srrip', 'ship' or 'hawkeye'.");

    blockOffsetBits = log2(bytesPerBlock);
    setIndexBits = log2(setsInCache);
    tagBits = bitsInAddress - blockOffsetBits - setIndexBits;

    cacheSets = std::vector<std::vector<CacheBlock>>(
        setsInCache,
        std::vector<CacheBlock>(blocksPerSet, {0, false, false, 0}));

    switch (eviction) {
        case OPT: policy = std::make_unique<OptPolicy>(); break;
        case SRRIP: policy = std::make_unique<SrripPolicy>(); break;
        case SHIP: policy = std::make_unique<ShipPolicy>(); break;
        case HAWKEYE: policy = std::make_unique<HawkeyePolicy>(setsInCache, blocksPerSet); break;
        default: break;
    }
}

int cacheHierarchy::setCacheBlock(int cacheLevelIdx, uint32_t address,
                                  CacheBlock block) {
    if (cacheLevelIdx >= static_cast<int>(path.size())) {
        if (block.dirty) {
            int bytesPerBlock = path.back()->getBytesPerBlock();
            int chunksToTransfer = bytesPerBlock / 4;
            return chunksToTransfer * processorCyclesForMM;
        }
        return 0;
    }

    auto& level = *path[cacheLevelIdx];
    uint32_t index = level.getSetIndex(address);
    uint32_t tag = level.getTag(address);

    block.tag = tag;
    block.timestamp = now;

    auto& set = level.getCache()[index];

    // Check if block already exists in this level
    for (size_t i = 0; i < set.size(); ++i) {
        if (set[i].valid && set[i].tag == tag) {
            if (block.dirty) set[i].dirty = true;
            if (level.getEvictionPolicy() == LRU) set[i].timestamp = now;
            if (auto* p = level.getPolicy()) p->onHit(set, static_cast<int>(i), ctx);
            return 0;
        }
    }

    // Check for an empty slot; otherwise LRU/FIFO evict the smallest timestamp
    int oldestIdx = 0;
    for (size_t i = 0; i < set.size(); ++i) {
        if (!set[i].valid) {
            set[i] = block;
            if (auto* p = level.getPolicy()) p->onFill(set, static_cast<int>(i), ctx);
            return 0;
        }
        if (set[i].timestamp < set[oldestIdx].timestamp) {
            oldestIdx = i;
        }
    }

    // Eviction required
    auto* policy = level.getPolicy();
    if (policy) {
        oldestIdx = policy->victim(set, ctx);
        policy->onEvict(set, oldestIdx);
    }
    auto evictedBlock = set[oldestIdx];
    uint32_t evictedAddress = level.getBlockBaseAddress(index, evictedBlock.tag);

    set[oldestIdx] = block;
    if (policy) policy->onFill(set, oldestIdx, ctx);

    int extraCycles = 0;
    if (evictedBlock.dirty && !level.getWriteThrough()) {
        extraCycles += setCacheBlock(cacheLevelIdx + 1, evictedAddress, evictedBlock);
    }

    return extraCycles;
}
