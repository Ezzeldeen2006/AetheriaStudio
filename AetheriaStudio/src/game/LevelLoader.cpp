#include "game/LevelLoader.hpp"

#include "core/Log.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace primordia::game {

std::filesystem::path LevelLoader::ResolveLevelsDir() {
    std::error_code ec;
    if (std::filesystem::exists("data/levels", ec)) return std::filesystem::path("data/levels");
    if (std::filesystem::exists("../data/levels", ec)) return std::filesystem::path("../data/levels");
    if (std::filesystem::exists("../../data/levels", ec)) return std::filesystem::path("../../data/levels");
    return std::filesystem::path("data/levels");
}

bool LevelLoader::LoadLevelFromFile(const std::filesystem::path& path, LevelSpec& out) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;

    try {
        nlohmann::json j = nlohmann::json::parse(ifs);
        LevelSpec spec;
        spec.id                = j.value("id", "L01");
        spec.name              = j.value("name", "Archipelago");
        spec.subtitle          = j.value("subtitle", "");
        spec.tip               = j.value("tip", "");
        spec.archetype         = sim::ParseArchetype(j.value("archetype", std::string("cove")));
        spec.seed              = j.value("seed", uint64_t{42});
        spec.durationSec       = j.value("duration_sec", 75.0f);
        spec.sunAzimuthStart   = j.value("sun_azimuth", 46.0f);
        spec.sunElevationStart = j.value("sun_elevation_start", 27.0f);
        spec.sunElevationEnd   = j.value("sun_elevation_end", 18.0f);
        spec.targetVegPct      = j.value("target_veg_pct", 10.0f);
        spec.requireTotemLink  = j.value("require_totem_link", true);

        if (j.contains("powers") && j["powers"].is_object()) {
            const auto& p = j["powers"];
            spec.powers.petrify = p.value("petrify", 2);
            spec.powers.rain    = p.value("rain", 2);
            spec.powers.uplift  = p.value("uplift", 2);
            spec.powers.still   = p.value("still", 1);
            spec.powers.meteor  = p.value("meteor", 1);
        }

        if (j.contains("disasters") && j["disasters"].is_array()) {
            for (const auto& dj : j["disasters"]) {
                DisasterEvent ev;
                ev.timeSec     = dj.value("time_sec", 10.0f);
                ev.strength    = dj.value("strength", 7.0f);
                ev.durationSec = dj.value("duration_sec", 15.0f);
                ev.targetX          = dj.value("x", 16.0f);
                ev.targetZ          = dj.value("z", 16.0f);
                ev.targetVillageIdx = dj.value("village_index", -1);
                ev.label            = dj.value("label", "");

                std::string k = dj.value("kind", "eruption");
                if (k == "tsunami")       ev.kind = DisasterKind::Tsunami;
                else if (k == "wildfire") ev.kind = DisasterKind::Wildfire;
                else if (k == "rain")     ev.kind = DisasterKind::Rain;
                else                      ev.kind = DisasterKind::Eruption;

                std::string eStr = dj.value("edge", "south");
                if (eStr == "west")       ev.edge = 0;
                else if (eStr == "east")  ev.edge = 1;
                else if (eStr == "north") ev.edge = 2;
                else                      ev.edge = 3;

                if (ev.label.empty()) {
                    if (ev.kind == DisasterKind::Tsunami) ev.label = "Soliton Tsunami";
                    else if (ev.kind == DisasterKind::Wildfire) ev.label = "Wildfire";
                    else if (ev.kind == DisasterKind::Rain) ev.label = "Monsoon Rain";
                    else ev.label = "Volcanic Eruption";
                }
                spec.disasters.push_back(std::move(ev));
            }
            std::sort(spec.disasters.begin(), spec.disasters.end(),
                      [](const DisasterEvent& a, const DisasterEvent& b) { return a.timeSec < b.timeSec; });
        }

        out = std::move(spec);
        return true;
    } catch (const std::exception& ex) {
        Logger::Instance().Error("Failed to parse level JSON " + path.string() + ": " + ex.what());
        return false;
    }
}

std::vector<LevelSpec> LevelLoader::LoadAllLevels() {
    std::vector<LevelSpec> levels;
    auto dir = ResolveLevelsDir();
    std::error_code ec;
    if (std::filesystem::exists(dir, ec)) {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto& f : files) {
            LevelSpec s;
            if (LoadLevelFromFile(f, s)) {
                levels.push_back(std::move(s));
            }
        }
    }
    if (levels.empty()) {
        LevelSpec fallback;
        fallback.disasters.push_back({10.0f, DisasterKind::Eruption, 7.5f, 16.0f, 3, 0.0f, 0.0f, -1, "Volcanic Eruption", false, false});
        fallback.disasters.push_back({34.0f, DisasterKind::Tsunami, 8.5f, 10.0f, 3, 0.0f, 0.0f, -1, "Southern Tsunami", false, false});
        levels.push_back(fallback);
    }
    return levels;
}

LevelSpec LevelLoader::FindOrDefault(const std::vector<LevelSpec>& levels, const std::string& id) {
    for (const auto& l : levels) {
        if (l.id == id) return l;
    }
    return levels.empty() ? LevelSpec{} : levels.front();
}

} // namespace primordia::game
