#pragma once
#include <cstdint>
#include <string>

class cacheHierarchy;

enum class TraceOperation { READ, WRITE, FETCH };

class TraceHandler {
   public:
    TraceHandler(const std::string& traceFile);
    void readTraces(cacheHierarchy& hierarchy);

    uint64_t getTotalLoads() const { return totalLoads; }
    uint64_t getTotalStores() const { return totalStores; }
    uint64_t getLoadHits() const { return loadHits; }
    uint64_t getLoadMisses() const { return loadMisses; }
    uint64_t getStoreHits() const { return storeHits; }
    uint64_t getStoreMisses() const { return storeMisses; }
    uint64_t getTotalCycles() const { return totalCycles; }

   private:
    const std::string traceFile;

    uint64_t totalLoads = 0;
    uint64_t totalStores = 0;
    uint64_t loadHits = 0;
    uint64_t loadMisses = 0;
    uint64_t storeHits = 0;
    uint64_t storeMisses = 0;
    uint64_t totalCycles = 0;
};