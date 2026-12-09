#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace primordia::game {

// Exact 64x64 grid Breadth-First Search verifying whether a continuous dry, lava-free,
// fire-free walkable route connects startXZ (Village) to goalXZ (Elemental Totem Shrine).
// If outPathXZ is provided and a path exists, populates world-space waypoints along the shortest route.
bool HasSafeWalkablePath64(
    const uint32_t walkMaskBits[128],
    const glm::vec2& startXZ,
    const glm::vec2& goalXZ,
    float worldSize,
    std::vector<glm::vec2>* outPathXZ = nullptr) noexcept;

// Finds the closest blocked gap coordinate along the BFS frontier between startXZ and goalXZ.
bool FindClosestBlockedGap64(
    const uint32_t walkMaskBits[128],
    const glm::vec2& startXZ,
    const glm::vec2& goalXZ,
    float worldSize,
    glm::vec2& outGapXZ) noexcept;

struct ObjectiveStatus {
    float villageHp = 100.0f;         // [0..100], drops under flood/lava/wildfire
    bool villageSafe = true;          // true if no active hazard at village right now
    bool totemLinked = false;         // live 64x64 BFS path between Village and Totem
    float vegetationPct = 0.0f;       // % of land cells covered in lush vegetation
    float elapsedSec = 0.0f;
    float durationSec = 90.0f;
    int starsEarned = 0;              // 1..3 stars on victory
    const char* activeHazard = "Calm";
};

} // namespace primordia::game
