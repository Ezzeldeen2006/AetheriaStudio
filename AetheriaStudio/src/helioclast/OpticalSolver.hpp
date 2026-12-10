#pragma once

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace primordia::helioclast {

enum SpectrumMask : uint8_t {
    SpecNone    = 0,
    SpecRed     = 1,
    SpecGreen   = 2,
    SpecBlue    = 4,
    SpecYellow  = 3,
    SpecMagenta = 5,
    SpecCyan    = 6,
    SpecWhite   = 7
};

enum class ConstructKind : uint8_t {
    HeliostatMirror  = 0,
    DispersionPrism  = 1,
    FresnelCondenser = 2,
    PhotoCollector   = 3,
    DiffractionAmp   = 4,
    ApexSingularity  = 5
};

enum class TargetPriority : uint8_t {
    First  = 0,
    Strong = 1,
    Boss   = 2
};

struct SolarEmitter {
    glm::vec2 posXZ{0.0f};
    glm::vec2 dirXZ{0.0f, 1.0f};
    uint8_t spectrum = SpecWhite;
    float power = 18.0f;
    float width = 0.85f;
};

struct OpticalConstruct {
    int id = 0;
    ConstructKind kind = ConstructKind::HeliostatMirror;
    glm::vec2 posXZ{0.0f};
    float yawRad = 0.0f;
    std::array<int, 3> pathTier{0, 0, 0}; // Bloons-style 3-path tiers (max 5-2-0 / 5-0-2)
    float radius = 2.6f;

    // Runtime optical & TD gameplay feedback
    float incomingPower = 0.0f;
    uint8_t incomingMask = SpecNone;
    float hitFlash = 0.0f;
    float totalDamage = 0.0f;
    float auraPowerMult = 1.0f;
    float abilityTimer = 0.0f;
    TargetPriority targetMode = TargetPriority::First;
};

struct BeamSegment {
    glm::vec2 startXZ{0.0f};
    glm::vec2 endXZ{0.0f};
    uint8_t spectrum = SpecWhite;
    float power = 10.0f;
    float width = 0.7f;
    int bounceDepth = 0;
    int sourceConstructId = -1;
    int hitConstructId = -1;
};

struct BeamReaction {
    glm::vec2 posXZ{0.0f};
    int kind = 0; // 0 = ThermalShock (R+B), 1 = HarmonicMelt (R+G), 2 = CryoShatter (G+B)
    float power = 10.0f;
    int sourceA = -1;
    int sourceB = -1;
};

glm::vec3 SpectrumToColor(uint8_t mask) noexcept;
const char* SpectrumName(uint8_t mask) noexcept;
const char* ConstructName(ConstructKind kind) noexcept;
const char* ConstructSummary(ConstructKind kind) noexcept;
const char* UpgradePathName(ConstructKind kind, int path) noexcept;
const char* UpgradePathDesc(ConstructKind kind, int path) noexcept;
const char* UpgradeTierName(ConstructKind kind, int path, int tier) noexcept;

// Deterministic 2D/3D GPU-synced optical ray-bounce, Snell RGB dispersion & cross-beam reaction solver.
class OpticalSolver {
public:
    static constexpr int kMaxBeams = 256;
    static constexpr int kMaxBounceDepth = 8;

    void Solve(
        const std::vector<SolarEmitter>& emitters,
        std::vector<OpticalConstruct>& constructs,
        float arenaRadius,
        std::vector<BeamSegment>& outBeams,
        std::vector<BeamReaction>& outReactions) const;
};

} // namespace primordia::helioclast
