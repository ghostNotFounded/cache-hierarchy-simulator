#include <iomanip>
#include "cache.hpp"
#include "globals.hpp"
#include "traces.hpp"

cacheHierarchy* hierarchy = nullptr;
int bitsInAddress = 0;

void printUsage(const char* progName) {
    std::cout << "Usage: " << progName << " [options] <trace_file.trace>\n"
              << "Options:\n"
              << "  -c, --config <path>   Path to TOML configuration file (default: config.toml)\n"
              << "  -j, --json            Output performance metrics in JSON format\n"
              << "  -h, --help            Show this help message\n";
}

int main(int argc, char** argv) {
    std::string configFile = "config.toml";
    std::string traceFile = "";
    bool jsonOutput = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-c" || arg == "--config") {
            if (i + 1 < argc) {
                configFile = argv[++i];
            } else {
                std::cerr << "Error: --config requires a file path.\n";
                return 1;
            }
        } else if (arg == "-j" || arg == "--json") {
            jsonOutput = true;
        } else if (!arg.starts_with("-")) {
            traceFile = arg;
        } else {
            std::cerr << "Error: Unknown option '" << arg << "'.\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    if (traceFile.empty() || !traceFile.ends_with(".trace")) {
        printUsage(argv[0]);
        return 1;
    }

    try {
        auto config = toml::parse_file(configFile);
        bitsInAddress = config["address_bits"].value_or(32);

        hierarchy = new cacheHierarchy(config);

        if (!jsonOutput) {
            std::cout << "Successfully created "
                      << hierarchy->getCacheLevels().size() << " cache level(s).\n";
        }

    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    TraceHandler traceHandler(traceFile);
    traceHandler.readTraces();

    int totalOps = traceHandler.getTotalLoads() + traceHandler.getTotalStores();
    int hits = traceHandler.getLoadHits() + traceHandler.getStoreHits();
    int misses = traceHandler.getLoadMisses() + traceHandler.getStoreMisses();
    double hitRate = totalOps > 0 ? static_cast<double>(hits) / totalOps : 0.0;
    double missRate = totalOps > 0 ? static_cast<double>(misses) / totalOps : 0.0;
    double amat = totalOps > 0 ? static_cast<double>(traceHandler.getTotalCycles()) / totalOps : 0.0;

    if (jsonOutput) {
        std::cout << "{\n"
                  << "  \"trace_file\": \"" << traceFile << "\",\n"
                  << "  \"cache_levels\": " << hierarchy->getCacheLevels().size() << ",\n"
                  << "  \"total_loads\": " << traceHandler.getTotalLoads() << ",\n"
                  << "  \"total_stores\": " << traceHandler.getTotalStores() << ",\n"
                  << "  \"load_hits\": " << traceHandler.getLoadHits() << ",\n"
                  << "  \"load_misses\": " << traceHandler.getLoadMisses() << ",\n"
                  << "  \"store_hits\": " << traceHandler.getStoreHits() << ",\n"
                  << "  \"store_misses\": " << traceHandler.getStoreMisses() << ",\n"
                  << "  \"hit_rate\": " << std::fixed << std::setprecision(6) << hitRate << ",\n"
                  << "  \"miss_rate\": " << std::fixed << std::setprecision(6) << missRate << ",\n"
                  << "  \"amat\": " << std::fixed << std::setprecision(4) << amat << ",\n"
                  << "  \"total_cycles\": " << traceHandler.getTotalCycles() << ",\n"
                  << "  \"levels\": [";
        auto levels = hierarchy->getAllLevels();
        for (size_t i = 0; i < levels.size(); ++i) {
            std::cout << (i ? ", " : "") << "{\"level\": \"" << levels[i]->getCacheLevel()
                      << "\", \"hits\": " << levels[i]->getHits()
                      << ", \"misses\": " << levels[i]->getMisses() << "}";
        }
        std::cout << "]\n}\n";
    } else {
        std::cout << "Total loads:      " << traceHandler.getTotalLoads() << "\n"
                  << "Total stores:     " << traceHandler.getTotalStores() << "\n\n"
                  << "Load hits:        " << traceHandler.getLoadHits() << "\n"
                  << "Load misses:      " << traceHandler.getLoadMisses() << "\n"
                  << "Store hits:       " << traceHandler.getStoreHits() << "\n"
                  << "Store misses:     " << traceHandler.getStoreMisses() << "\n\n"
                  << "Hit Rate:         " << hitRate << "\n"
                  << "Miss Rate:        " << missRate << "\n\n"
                  << "AMAT:             " << amat << "\n"
                  << "Total cycles:     " << traceHandler.getTotalCycles() << "\n";
        for (auto* l : hierarchy->getAllLevels()) {
            std::cout << l->getCacheLevel() << ": " << l->getHits() << " hits, "
                      << l->getMisses() << " misses\n";
        }
    }

    delete hierarchy;
    hierarchy = nullptr;
    return 0;
}