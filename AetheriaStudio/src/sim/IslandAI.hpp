#pragma once

#include "sim/IslandGenerator.hpp"

#include <cstdint>
#include <string>

namespace primordia::sim {

enum class IslandAIStyle : uint8_t {
    Balanced         = 0,
    VolcanicGauntlet = 1,
    LagoonMaze       = 2
};

struct IslandFitnessReport {
    int overallScore = 0;
    int landScore = 0;
    int terraceScore = 0;
    int dramaScore = 0;
    int candidatesEvaluated = 0;
    uint64_t winningSeed = 42;
    IslandArchetype winningArchetype = IslandArchetype::VolcanicCove;
    std::string styleName = "Balanced Archipelago";
};

// One-click Evolutionary AI Island Architect:
// Evaluates 8 candidate (archetype, seed) islands at fast 128x128 resolution across
// land-ratio, village terrace flatness, elevation drama, and totem-village separation,
// then generates the highest-scoring island at full gridResolution (512x512).
IslandHeightfield GenerateAIEvolvedIsland(
    IslandAIStyle style,
    uint64_t baseSeed,
    IslandFitnessReport& outReport,
    int gridResolution = 512);

} // namespace primordia::sim
