#include "traces.hpp"

#include "cache.hpp"
#include "globals.hpp"

#include <unordered_map>
#include <vector>

TraceHandler::TraceHandler(const std::string& traceFile)
    : traceFile(traceFile) {}

void TraceHandler::readTraces() {
    std::ifstream traceFileStream(traceFile);
    if (!traceFileStream.is_open()) {
        std::cerr << "Error: Could not open trace file '" << traceFile
                  << "'.\n";
        exit(1);
    }

    if (!hierarchy) {
        std::cerr << "Error: Cache hierarchy is not initialized.\n";
        exit(1);
    }

    struct Record {
        TraceOperation op;
        uint32_t address;
        int instructionsSinceLastAccess;
        uint32_t pc;
    };
    std::vector<Record> records;

    std::string line;
    while (std::getline(traceFileStream, line)) {
        char operation;
        std::string address;
        int instructionsSinceLastAccess;
        std::string pc;

        std::istringstream iss(line);
        iss >> operation >> address >> instructionsSinceLastAccess >> pc;

        TraceOperation opType;

        if (std::tolower(operation) == 'l') {
            opType = TraceOperation::READ;
        } else if (std::tolower(operation) == 's') {
            opType = TraceOperation::WRITE;
        } else if (std::tolower(operation) == 'i') {
            opType = TraceOperation::FETCH;
        } else {
            std::cerr << "Error: Invalid operation '" << operation
                      << "' in trace file.\n";
            exit(1);
        }

        records.push_back({opType,
                           static_cast<uint32_t>(std::stoull(address, nullptr, 16)),
                           instructionsSinceLastAccess,
                           pc.empty() ? 0u : static_cast<uint32_t>(std::stoull(pc, nullptr, 16))});
    }

    std::vector<uint64_t> nextUse;
    if (hierarchy->needsFuture()) {
        nextUse.assign(records.size(), UINT64_MAX);
        std::unordered_map<uint64_t, uint64_t> seen;
        for (size_t i = records.size(); i-- > 0;) {
            bool fetch = records[i].op == TraceOperation::FETCH;
            int offsetBits = hierarchy->firstLevel(records[i].op).getBlockOffsetBits();
            uint64_t key = (uint64_t{fetch} << 32) | (records[i].address >> offsetBits);
            auto it = seen.find(key);
            if (it != seen.end()) nextUse[i] = it->second;
            seen[key] = i;
        }
    }

    for (size_t i = 0; i < records.size(); ++i) {
        const auto& r = records[i];
        AccessCtx ctx{r.pc, nextUse.empty() ? UINT64_MAX : nextUse[i]};
        std::vector<int> stats = hierarchy->handleTrace(
            r.op, r.address, r.instructionsSinceLastAccess, ctx);

        totalLoads += stats[0];
        totalStores += stats[1];
        loadHits += stats[2];
        loadMisses += stats[3];
        storeHits += stats[4];
        storeMisses += stats[5];
        totalCycles += stats[6];
    }
}
