#include "harness/CommandLine.hpp"

#include <algorithm>
#include <sstream>
#include <string_view>

namespace primordia::harness {

namespace {

bool ParseUint64(std::string_view s, uint64_t& out) {
    try {
        size_t pos = 0;
        unsigned long long v = std::stoull(std::string(s), &pos);
        if (pos == s.size()) {
            out = static_cast<uint64_t>(v);
            return true;
        }
    } catch (...) {}
    return false;
}

bool ParseInt(std::string_view s, int& out) {
    try {
        size_t pos = 0;
        int v = std::stoi(std::string(s), &pos);
        if (pos == s.size()) {
            out = v;
            return true;
        }
    } catch (...) {}
    return false;
}

} // namespace

CliOptions ParseCommandLine(int argc, const char* const* argv) {
    CliOptions opts;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i] ? argv[i] : "";
        auto nextVal = [&]() -> std::string {
            if (i + 1 < argc && argv[i + 1] != nullptr) {
                return std::string(argv[++i]);
            }
            return {};
        };

        if (arg == "--headless") {
            opts.headless = true;
        } else if (arg == "--help" || arg == "-h") {
            opts.showHelp = true;
        } else if (arg == "--ticks") {
            uint64_t v = 0;
            if (ParseUint64(nextVal(), v)) opts.ticks = v;
        } else if (arg == "--seed") {
            uint64_t v = 0;
            if (ParseUint64(nextVal(), v)) opts.seed = v;
        } else if (arg == "--width") {
            int v = 0;
            if (ParseInt(nextVal(), v) && v >= 64) opts.width = v;
        } else if (arg == "--height") {
            int v = 0;
            if (ParseInt(nextVal(), v) && v >= 64) opts.height = v;
        } else if (arg == "--level") {
            opts.level = nextVal();
        } else if (arg == "--script" || arg == "--replay") {
            opts.scriptPath = nextVal();
        } else if (arg == "--record") {
            opts.recordPath = nextVal();
        } else if (arg == "--out") {
            opts.outDir = nextVal();
        } else if (arg == "--report") {
            opts.reportPath = nextVal();
        } else if (arg == "--view") {
            opts.initialView = nextVal();
        } else if (arg == "--game") {
            opts.gameMode = nextVal();
        } else if (arg == "--arena") {
            int v = 0;
            if (ParseInt(nextVal(), v)) opts.arena = std::clamp(v, 0, 2);
        } else if (arg == "--hub-tab") {
            int v = 0;
            if (ParseInt(nextVal(), v)) opts.hubTab = std::clamp(v, 0, 4);
        } else if (arg == "--cutscene") {
            int v = -1;
            if (ParseInt(nextVal(), v)) opts.initialCutscene = std::clamp(v, 0, 4);
        } else if (arg == "--scout-pov") {
            opts.startScoutPov = true;
        } else if (arg == "--capture-seq") {
            uint64_t s = 0, e = 0, st = 2;
            if (ParseUint64(nextVal(), s) && ParseUint64(nextVal(), e) && ParseUint64(nextVal(), st)) {
                opts.captureSeqStart = s;
                opts.captureSeqEnd = e;
                opts.captureSeqStep = std::max<uint64_t>(st, 1);
            }
        } else if (arg == "--sandbox") {
            opts.sandbox = true;
        } else if (arg == "--boss-showcase") {
            opts.bossShowcase = true;
        } else if (arg == "--ai-vision") {
            opts.aiVision = true;
        } else if (arg == "--ai-map") {
            opts.aiMap = true;
        } else if (arg == "--capture") {
            std::string list = nextVal();
            std::stringstream ss(list);
            std::string token;
            while (std::getline(ss, token, ',')) {
                uint64_t tick = 0;
                if (ParseUint64(token, tick)) {
                    opts.captureTicks.push_back(tick);
                }
            }
            std::sort(opts.captureTicks.begin(), opts.captureTicks.end());
            opts.captureTicks.erase(
                std::unique(opts.captureTicks.begin(), opts.captureTicks.end()),
                opts.captureTicks.end());
        } else if (arg == "--set") {
            std::string kv = nextVal();
            auto eq = kv.find('=');
            if (eq != std::string::npos && eq > 0) {
                opts.overrides[kv.substr(0, eq)] = kv.substr(eq + 1);
            }
        }
    }

    if (opts.headless && opts.ticks == 0) {
        opts.ticks = 60;
    }
    if (opts.headless && opts.reportPath.empty()) {
        opts.reportPath = opts.outDir + "/report.json";
    }
    return opts;
}

std::string UsageString() {
    return
        "AETHERIA STUDIO (HELIOCLAST & PRIMORDIA) CLI Harness\n"
        "  --headless              Run with hidden OpenGL 4.6 window\n"
        "  --game <hub|primordia|helioclast>  Initial experience mode\n"
        "  --arena <0|1|2>         HELIOCLAST arena index (default: 0)\n"
        "  --hub-tab <0..4>        Initial Hub tab (WarRoom|Campaigns|Hangar3D|Story|Sandbox)\n"
        "  --cutscene <0..4>       Open illustrated story cutscene ID on startup\n"
        "  --scout-pov             Start in [F2] Ground/Deck Scout POV camera\n"
        "  --capture-seq S E STEP  Capture sequential 1080p PNG frames from tick S to E every STEP\n"
        "  --sandbox               Launch experience in Sandbox mode\n"
        "  --boss-showcase         Launch HELIOCLAST RGB Boss Showcase\n"
        "  --ai-vision             Enable AI Vision overlay on startup\n"
        "  --ai-map                Generate an AI-evolved island or arena\n"
        "  --ticks <N>             Number of fixed 1/60s ticks to run (headless default: 60)\n"
        "  --seed <S>              Deterministic RNG / procedural island seed (default: 42)\n"
        "  --level <ID>            PRIMORDIA level identifier (default: L01)\n"
        "  --width <W>             Viewport width (default: 1280)\n"
        "  --height <H>            Viewport height (default: 720)\n"
        "  --view <NAME>           Initial debug view (final|albedo|normal|depth|entity|csm|quad)\n"
        "  --script <PATH>         Deterministic harness script file\n"
        "  --capture <t1,t2,...>   Comma-separated tick numbers to capture PNG frames\n"
        "  --out <DIR>             Output directory for captured PNGs (default: runs/latest)\n"
        "  --report <PATH>         Output JSON verification report path\n"
        "  --set <k=v>             Override runtime config key (repeatable)\n";
}

} // namespace primordia::harness
