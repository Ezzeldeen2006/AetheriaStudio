#pragma once

#include "sim/IslandGenerator.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace primordia::game {

enum class DisasterKind : uint8_t {
    Eruption = 0,
    Tsunami  = 1,
    Wildfire = 2,
    Rain     = 3
};

struct DisasterEvent {
    float timeSec = 15.0f;
    DisasterKind kind = DisasterKind::Eruption;
    float strength = 7.0f;      // eruption rate m/s, tsunami wave height m, or wildfire radius m
    float durationSec = 18.0f;
    int edge = 3;               // tsunami edge: 0=west, 1=east, 2=north, 3=south
    float targetX = 12.0f;      // optional wildfire ignition X
    float targetZ = 18.0f;      // optional wildfire ignition Z
    int targetVillageIdx = -1;  // optional explicit village index (0..2) for archetype-safe wildfires
    std::string label;
    bool telegraphed = false;
    bool triggered = false;
};

struct StartingPowers {
    int petrify = 2;   // [1]
    int rain    = 2;   // [2]
    int uplift  = 2;   // [3]
    int still   = 1;   // [4]
    int meteor  = 1;   // [5]
};

struct LevelSpec {
    std::string id = "L01";
    std::string name = "Tether Severed";
    std::string subtitle = "Quench the volcano and weather the southern tide.";
    std::string tip = "Hold LMB to Inhale ocean water, then hold RMB over lava to forge an Obsidian wall!";
    sim::IslandArchetype archetype = sim::IslandArchetype::VolcanicCove;
    uint64_t seed = 42;
    float durationSec = 75.0f;
    float sunAzimuthStart = 46.0f;
    float sunElevationStart = 27.0f;
    float sunElevationEnd = 18.0f;
    float targetVegPct = 10.0f;
    bool requireTotemLink = true;
    StartingPowers powers{};
    std::vector<DisasterEvent> disasters;
};

class LevelLoader {
public:
    static std::filesystem::path ResolveLevelsDir();
    static bool LoadLevelFromFile(const std::filesystem::path& path, LevelSpec& out);
    static std::vector<LevelSpec> LoadAllLevels();
    static LevelSpec FindOrDefault(const std::vector<LevelSpec>& levels, const std::string& id);
};

} // namespace primordia::game
