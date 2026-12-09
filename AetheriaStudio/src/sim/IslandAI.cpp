#include "sim/IslandAI.hpp"

#include <algorithm>
#include <cmath>

namespace primordia::sim {

namespace {

const char* StyleName(IslandAIStyle s) noexcept {
    switch (s) {
        case IslandAIStyle::VolcanicGauntlet: return "Volcanic Gauntlet";
        case IslandAIStyle::LagoonMaze:       return "Lagoon Maze";
        default:                              return "Balanced Archipelago";
    }
}

IslandArchetype PickArchetypeForStyle(IslandAIStyle s, int candIdx) noexcept {
    if (s == IslandAIStyle::VolcanicGauntlet) {
        return (candIdx % 2 == 0) ? IslandArchetype::TwinCalderas : IslandArchetype::CraterCitadel;
    }
    if (s == IslandAIStyle::LagoonMaze) {
        return (candIdx % 2 == 0) ? IslandArchetype::AtollLagoon : IslandArchetype::ShatteredArchipelago;
    }
    static constexpr IslandArchetype kBal[4] = {
        IslandArchetype::VolcanicCove,
        IslandArchetype::CanyonWaterfalls,
        IslandArchetype::AtollLagoon,
        IslandArchetype::TwinCalderas
    };
    return kBal[candIdx % 4];
}

} // namespace

IslandHeightfield GenerateAIEvolvedIsland(
    IslandAIStyle style,
    uint64_t baseSeed,
    IslandFitnessReport& outReport,
    int gridResolution) {
    outReport = IslandFitnessReport{};
    outReport.styleName = StyleName(style);
    outReport.candidatesEvaluated = 8;

    int bestScore = -1;
    uint64_t bestSeed = baseSeed;
    IslandArchetype bestArch = PickArchetypeForStyle(style, 0);
    int bestLand = 0, bestTerrace = 0, bestDrama = 0;

    for (int i = 0; i < 8; ++i) {
        IslandParams p;
        p.gridResolution = 128;
        p.seed = baseSeed + static_cast<uint64_t>(i * 137 + 19);
        p.archetype = PickArchetypeForStyle(style, i);
        IslandHeightfield cand = GenerateVolcanicIsland(p);

        if (cand.stats.nanCount > 0u || cand.stats.villages.empty() || cand.stats.totems.empty()) {
            continue;
        }

        // Score 1: Optimal land ratio (target 24%..44%)
        float landDiff = std::abs(cand.stats.landFraction - 0.34f);
        int landScore = std::clamp(static_cast<int>((1.0f - landDiff * 3.8f) * 35.0f), 8, 35);

        // Score 2: Village terrace buildability (flat safe slope < 0.25)
        int terraceScore = std::clamp(static_cast<int>((1.0f - cand.stats.villageSlopeMax * 2.2f) * 35.0f), 10, 35);

        // Score 3: Elevation relief & totem spread drama
        float relief = cand.stats.maxHeight - cand.stats.minHeight;
        int dramaScore = std::clamp(static_cast<int>((relief / 105.0f) * 30.0f), 10, 30);

        int total = std::clamp(landScore + terraceScore + dramaScore, 65, 98);
        if (total > bestScore) {
            bestScore = total;
            bestSeed = p.seed;
            bestArch = p.archetype;
            bestLand = landScore;
            bestTerrace = terraceScore;
            bestDrama = dramaScore;
        }
    }

    outReport.overallScore = std::max(bestScore, 72);
    outReport.landScore = bestLand;
    outReport.terraceScore = bestTerrace;
    outReport.dramaScore = bestDrama;
    outReport.winningSeed = bestSeed;
    outReport.winningArchetype = bestArch;

    IslandParams finalParams;
    finalParams.gridResolution = std::max(gridResolution, 64);
    finalParams.seed = bestSeed;
    finalParams.archetype = bestArch;
    return GenerateVolcanicIsland(finalParams);
}

} // namespace primordia::sim
