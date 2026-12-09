#pragma once

#include "helioclast/OpticalSolver.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace primordia::helioclast {

// 24x24 spatial threat field over [-arenaRadius, +arenaRadius] for real-time A* laser-avoidance.
class HelioThreatGrid {
public:
    static constexpr int kRes = 24;

    void Rebuild(
        const std::vector<BeamSegment>& beams,
        const std::vector<BeamReaction>& reactions,
        float arenaRadius);

    float ThreatAt(int gx, int gz) const noexcept;
    float ThreatAtWorld(glm::vec2 posXZ) const noexcept;
    glm::vec2 CellWorldCenter(int gx, int gz) const noexcept;
    float ArenaRadius() const noexcept { return arenaRadius_; }

    // Runs corridor-bounded 8-neighbor A* from startXZ toward Solar Heart (0,0).
    // Detours are strictly bounded within corridorHalfWidth of laneSpine so enemies never rim-hug.
    std::vector<glm::vec2> FindCorridorPathAStar(
        glm::vec2 startXZ,
        const std::vector<glm::vec2>& laneSpine,
        float avoidanceWeight,
        float corridorHalfWidth = 11.5f) const;

private:
    float arenaRadius_ = 82.0f;
    std::array<float, kRes * kRes> cells_{};
};

struct CommanderTelemetry {
    float redShare = 0.25f;
    float greenShare = 0.25f;
    float blueShare = 0.25f;
    float whiteShare = 0.25f;
    std::string stanceName = "Balanced Assault";
    std::string counterReason = "Observing your optical rig";
    bool mercyActive = false;
    int counterPct = 15; // Capped <= 30% so waves stay fun and 100% beatable!
    float bountyMult = 1.0f;
};

// Fair, capped, rubber-banded Adaptive AI Wave Commander.
class HelioWaveCommander {
public:
    void Analyze(const std::vector<BeamSegment>& beams, float heartHpFrac);
    const CommanderTelemetry& Telemetry() const noexcept { return tel_; }
    uint8_t DominantSpectrum() const noexcept { return dominantSpec_; }

private:
    CommanderTelemetry tel_{};
    uint8_t dominantSpec_ = SpecWhite;
};

struct GeneratedArena {
    std::vector<std::vector<glm::vec2>> lanes;
    std::vector<glm::vec2> pillarPositionsXZ;
    float sunAngleDeg = 26.0f;
    int fitnessScore = 85;
    int laneCount = 2;
    float minLaneLength = 65.0f;
    float buildablePct = 78.0f;
    std::string arenaTitle = "AI Evolved Sanctum";
};

// One-click Evolutionary AI Arena Generator (evaluates 12 candidate topologies & picks highest fitness).
GeneratedArena GenerateAIEvolvedArena(uint32_t seed);

} // namespace primordia::helioclast
