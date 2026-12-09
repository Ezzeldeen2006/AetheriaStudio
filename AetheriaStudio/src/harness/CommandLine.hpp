#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace primordia::harness {

struct CliOptions {
    bool headless = false;
    bool showHelp = false;
    uint64_t ticks = 0;            // 0 = interactive unlimited loop (unless headless -> defaults to 60)
    uint64_t seed = 42;
    int width = 1280;
    int height = 720;
    std::string level = "L01";
    std::string scriptPath;
    std::string recordPath;
    std::string outDir = "runs/latest";
    std::string reportPath;        // defaults to <outDir>/report.json when headless or requested
    std::string initialView = "final";
    std::string gameMode;          // "", "hub", "primordia", "helioclast"
    int arena = 0;                 // HELIOCLAST arena index (0..2)
    int hubTab = 0;                // AETHERIA Hub tab (0..4)
    int initialCutscene = -1;      // Open illustrated cutscene ID on startup (0..4)
    bool startScoutPov = false;    // Start in [F2] Ground/Deck Scout POV
    bool sandbox = false;          // Start directly in sandbox mode
    bool bossShowcase = false;     // Start HELIOCLAST in RGB Boss Showcase rig
    bool aiVision = false;         // Start with [B] AI Vision overlay enabled
    bool aiMap = false;            // Start with 1-click Evolutionary AI generated map/arena
    std::vector<uint64_t> captureTicks;
    uint64_t captureSeqStart = 0;
    uint64_t captureSeqEnd = 0;
    uint64_t captureSeqStep = 0;
    std::unordered_map<std::string, std::string> overrides;
};

CliOptions ParseCommandLine(int argc, const char* const* argv);
std::string UsageString();

} // namespace primordia::harness
