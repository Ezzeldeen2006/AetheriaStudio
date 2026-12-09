#include "sim/IslandGenerator.hpp"

#include "core/Rng.hpp"

#include <algorithm>
#include <cmath>

namespace primordia::sim {

namespace {

float Fade(float t) noexcept {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float Lerp(float a, float b, float t) noexcept {
    return a + (b - a) * t;
}

float SmoothStep(float e0, float e1, float x) noexcept {
    float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float HashGrid(int ix, int iz, uint64_t seed) noexcept {
    uint64_t h = static_cast<uint64_t>(static_cast<int64_t>(ix)) * 374761393ULL
               + static_cast<uint64_t>(static_cast<int64_t>(iz)) * 668265263ULL
               + seed * 1442695040888963407ULL;
    h = (h ^ (h >> 13u)) * 1274126177ULL;
    h ^= (h >> 16u);
    return static_cast<float>(h & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

float GradDot(int ix, int iz, float dx, float dz, uint64_t seed) noexcept {
    float angle = HashGrid(ix, iz, seed) * 6.28318530718f;
    return std::cos(angle) * dx + std::sin(angle) * dz;
}

float GradientNoise2D(float x, float z, uint64_t seed) noexcept {
    int ix = static_cast<int>(std::floor(x));
    int iz = static_cast<int>(std::floor(z));
    float fx = x - static_cast<float>(ix);
    float fz = z - static_cast<float>(iz);
    float u = Fade(fx);
    float v = Fade(fz);

    float n00 = GradDot(ix,     iz,     fx,        fz,        seed);
    float n10 = GradDot(ix + 1, iz,     fx - 1.0f, fz,        seed);
    float n01 = GradDot(ix,     iz + 1, fx,        fz - 1.0f, seed);
    float n11 = GradDot(ix + 1, iz + 1, fx - 1.0f, fz - 1.0f, seed);

    return Lerp(Lerp(n00, n10, u), Lerp(n01, n11, u), v) * 0.70710678f + 0.5f;
}

float Fbm2D(float x, float z, uint64_t seed, int octaves = 5) noexcept {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    float px = x;
    float pz = z;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * GradientNoise2D(px, pz, seed + static_cast<uint64_t>(i) * 97ULL);
        norm += amp;
        amp *= 0.5f;
        float nx = (0.80f * px - 0.60f * pz) * 2.03f + 13.7f;
        float nz = (0.60f * px + 0.80f * pz) * 2.03f - 9.3f;
        px = nx;
        pz = nz;
    }
    return std::clamp(sum / std::max(norm, 1e-6f), 0.0f, 1.0f);
}

float RidgedFbm2D(float x, float z, uint64_t seed, int octaves = 5) noexcept {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    float px = x;
    float pz = z;
    for (int i = 0; i < octaves; ++i) {
        float n = GradientNoise2D(px, pz, seed + static_cast<uint64_t>(i) * 131ULL);
        float ridge = 1.0f - std::abs(2.0f * n - 1.0f);
        ridge *= ridge;
        sum += amp * ridge;
        norm += amp;
        amp *= 0.5f;
        float nx = (0.80f * px + 0.60f * pz) * 2.11f - 7.1f;
        float nz = (-0.60f * px + 0.80f * pz) * 2.11f + 19.4f;
        px = nx;
        pz = nz;
    }
    return std::clamp(sum / std::max(norm, 1e-6f), 0.0f, 1.0f);
}

float DistToSegment2D(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b, float& outT) noexcept {
    glm::vec2 ab = b - a;
    float denom = glm::dot(ab, ab);
    outT = (denom > 1e-6f) ? std::clamp(glm::dot(p - a, ab) / denom, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * outT));
}

glm::vec3 PowerCrystalColor(int powerSlot) noexcept {
    switch (powerSlot) {
        case 0:  return glm::vec3(0.45f, 0.72f, 1.00f); // Petrify: Diamond Ice-Blue
        case 1:  return glm::vec3(0.18f, 0.92f, 0.65f); // Rainstorm: Emerald Jade
        case 2:  return glm::vec3(1.00f, 0.74f, 0.24f); // Uplift: Golden Amber
        case 3:  return glm::vec3(0.16f, 0.94f, 0.90f); // Jellify Water: Crystalline Teal
        default: return glm::vec3(1.00f, 0.34f, 0.14f); // Meteor: Volcanic Crimson
    }
}

float EvalVolcanoCone(
    const glm::vec2& wp,
    const glm::vec2& center,
    float calderaRadius,
    float maxElev,
    const glm::vec2& breachTarget,
    float ridges,
    float fineCrags,
    float landNoise,
    float& outGlow) noexcept {
    float dc = glm::length(wp - center);
    float angFromPeak = std::atan2(wp.y - center.y, wp.x - center.x);
    float radialGullies = (std::sin(angFromPeak * 7.0f + landNoise * 4.5f) * 0.5f + 0.5f)
                        * SmoothStep(calderaRadius * 0.9f, calderaRadius * 1.8f, dc)
                        * (1.0f - SmoothStep(48.0f, 88.0f, dc));

    float coneProfile  = std::exp(-(dc * dc) / (2.0f * 44.0f * 44.0f));
    float rimRing      = std::exp(-std::pow((dc - calderaRadius) / 7.5f, 2.0f));
    float calderaCarve = 1.0f - SmoothStep(calderaRadius * 0.38f, calderaRadius * 1.06f, dc);

    float breachDir = std::atan2(breachTarget.y - center.y, breachTarget.x - center.x);
    float angDelta  = std::abs(std::atan2(std::sin(angFromPeak - breachDir), std::cos(angFromPeak - breachDir)));
    float notchMask = (1.0f - SmoothStep(0.14f, 0.44f, angDelta))
                    * SmoothStep(calderaRadius * 0.30f, calderaRadius * 0.85f, dc)
                    * (1.0f - SmoothStep(calderaRadius * 0.72f, calderaRadius * 2.15f, dc));

    outGlow = std::max(outGlow, 1.0f - SmoothStep(calderaRadius * 0.22f, calderaRadius * 0.72f, dc));

    return coneProfile * maxElev * 0.82f
         + coneProfile * (ridges * 10.5f + fineCrags * 4.2f)
         + rimRing * 11.5f
         - radialGullies * 4.8f
         - calderaCarve * 24.5f
         - notchMask * 11.5f;
}

} // namespace

IslandHeightfield GenerateVolcanicIsland(const IslandParams& params) {
    IslandHeightfield hf;
    hf.params = params;
    const int res = std::max(params.gridResolution, 32);
    hf.params.gridResolution = res;

    const size_t count = static_cast<size_t>(res) * static_cast<size_t>(res);
    hf.bedrock.resize(count, 0.0f);
    hf.sand.resize(count, 0.0f);
    hf.heights.resize(count, 0.0f);
    hf.craterGlow.resize(count, 0.0f);
    hf.vegInit.resize(count, 0.0f);
    hf.riverMask.resize(count, 0.0f);
    hf.normals.resize(count, glm::vec3(0.0f, 1.0f, 0.0f));

    Rng rng(params.seed);
    const float halfSize = params.worldSize * 0.5f;
    const float cellSize = params.worldSize / static_cast<float>(res - 1);
    const float kS = params.worldSize / 512.0f;

    const float layoutAngle = (params.archetype == IslandArchetype::VolcanicCove)
        ? rng.NextRange(-0.42f, 0.42f)
        : rng.NextRange(-0.28f, 0.28f);
    const float cosA = std::cos(layoutAngle);
    const float sinA = std::sin(layoutAngle);
    auto rotPt = [&](glm::vec2 p) -> glm::vec2 {
        glm::vec2 sp = p * kS;
        return glm::vec2(sp.x * cosA - sp.y * sinA, sp.x * sinA + sp.y * cosA);
    };

    auto smoothLobe = [](const glm::vec2& p, const glm::vec2& c, float rx, float rz) {
        glm::vec2 d((p.x - c.x) / rx, (p.y - c.y) / rz);
        return 1.0f - SmoothStep(0.05f, 1.0f, glm::length(d));
    };

    // Archetype-specific landmarks & site specs
    struct PlannedVillage { glm::vec2 xz; glm::vec2 bayTarget; std::string name; };
    struct PlannedTotem   { glm::vec2 xz; float minH; int powerSlot; std::string name; };

    std::vector<PlannedVillage> plannedVillages;
    std::vector<PlannedTotem>   plannedTotems;

    glm::vec2 volcanoPos    = rotPt(glm::vec2(-34.0f + rng.NextRange(-6.0f, 6.0f), -58.0f + rng.NextRange(-6.0f, 6.0f)));
    float calderaRadius     = rng.NextRange(18.5f, 22.0f) * kS;
    glm::vec2 volcanoPosB   = rotPt(glm::vec2(86.0f, -64.0f));
    float calderaRadiusB    = 18.0f * kS;
    bool hasSecondVolcano   = false;
    bool hasSpringShrine    = false;

    glm::vec2 r0 = rotPt(glm::vec2(-4.0f, -26.0f));
    glm::vec2 r1 = rotPt(glm::vec2(26.0f, 8.0f));
    glm::vec2 r2 = rotPt(glm::vec2(48.0f, 34.0f));
    glm::vec2 r3 = rotPt(glm::vec2(16.0f, 76.0f));
    glm::vec2 breachSpotB = rotPt(glm::vec2(62.0f, -34.0f));
    glm::vec2 passageXZ   = rotPt(glm::vec2(118.0f, -64.0f));
    glm::vec2 wfSpring    = r0;
    glm::vec2 wfTier1     = r1;
    glm::vec2 wfPool      = r2;
    glm::vec2 wfMouth     = r3;

    if (params.archetype == IslandArchetype::VolcanicCove) {
        hasSpringShrine = true;
        wfSpring = rotPt(glm::vec2(84.0f, -72.0f));
        wfTier1  = rotPt(glm::vec2(64.0f, -38.0f));
        wfPool   = rotPt(glm::vec2(26.0f, -6.0f));
        wfMouth  = rotPt(glm::vec2(-14.0f, 66.0f));
        plannedVillages.push_back({rotPt(glm::vec2(52.0f, 36.0f)), rotPt(glm::vec2(-4.0f, 80.0f)), "Sunlit Cove Village"});
        plannedTotems.push_back({rotPt(glm::vec2(-84.0f, 28.0f)), 10.5f, 0, "Relay: Petrify"});
        plannedTotems.push_back({rotPt(glm::vec2(96.0f, -26.0f)), 9.5f, 3, "Relay: Cryo-Lock"});
        passageXZ = rotPt(glm::vec2(124.0f, -68.0f));
    } else if (params.archetype == IslandArchetype::AtollLagoon) {
        volcanoPos    = rotPt(glm::vec2(-104.0f, -74.0f));
        calderaRadius = 17.5f * kS;
        r0 = rotPt(glm::vec2(-78.0f, -52.0f));
        r1 = rotPt(glm::vec2(-48.0f, -28.0f));
        r2 = rotPt(glm::vec2(-16.0f, -12.0f));
        r3 = rotPt(glm::vec2(0.0f, 0.0f));
        plannedVillages.push_back({rotPt(glm::vec2(28.0f, 78.0f)), rotPt(glm::vec2(0.0f, 6.0f)), "Lagoon Atoll Village"});
        plannedTotems.push_back({rotPt(glm::vec2(-92.0f, 52.0f)), 8.5f, 2, "Relay: Uplift"});
        plannedTotems.push_back({rotPt(glm::vec2(96.0f, -34.0f)), 9.0f, 3, "Relay: Cryo-Lock"});
        passageXZ = rotPt(glm::vec2(102.0f, 56.0f));
    } else if (params.archetype == IslandArchetype::TwinCalderas) {
        hasSecondVolcano = true;
        hasSpringShrine  = true;
        wfSpring       = rotPt(glm::vec2(0.0f, -54.0f));
        volcanoPos     = rotPt(glm::vec2(-82.0f, -60.0f));
        calderaRadius  = 19.5f * kS;
        volcanoPosB    = rotPt(glm::vec2(82.0f, -60.0f));
        calderaRadiusB = 19.5f * kS;
        r0 = rotPt(glm::vec2(-48.0f, -32.0f));
        r1 = rotPt(glm::vec2(-16.0f, 0.0f));
        r2 = rotPt(glm::vec2(0.0f, 32.0f));
        r3 = rotPt(glm::vec2(0.0f, 80.0f));
        breachSpotB = rotPt(glm::vec2(48.0f, -32.0f));
        plannedVillages.push_back({rotPt(glm::vec2(-56.0f, 56.0f)), rotPt(glm::vec2(-16.0f, 92.0f)), "West Caldera Village"});
        plannedVillages.push_back({rotPt(glm::vec2(56.0f, 56.0f)),  rotPt(glm::vec2(16.0f, 92.0f)),  "East Caldera Village"});
        plannedTotems.push_back({rotPt(glm::vec2(0.0f, 14.0f)),   9.5f, 0, "Relay: Petrify"});
        plannedTotems.push_back({rotPt(glm::vec2(114.0f, 30.0f)), 10.0f, 4, "Relay: Meteor"});
        passageXZ = rotPt(glm::vec2(0.0f, -108.0f));
    } else if (params.archetype == IslandArchetype::CanyonWaterfalls) {
        hasSpringShrine = true;
        volcanoPos    = rotPt(glm::vec2(-96.0f, -74.0f));
        calderaRadius = 18.0f * kS;
        r0 = rotPt(glm::vec2(20.0f, -70.0f));
        wfSpring = r0;
        r1 = rotPt(glm::vec2(16.0f, -20.0f));
        r2 = rotPt(glm::vec2(10.0f,  26.0f));
        r3 = rotPt(glm::vec2(4.0f,  80.0f));
        plannedVillages.push_back({rotPt(glm::vec2(-42.0f, 48.0f)), rotPt(glm::vec2(0.0f, 88.0f)), "West Falls Village"});
        plannedVillages.push_back({rotPt(glm::vec2(60.0f, 44.0f)),  rotPt(glm::vec2(14.0f, 88.0f)), "Delta Terrace Village"});
        plannedTotems.push_back({rotPt(glm::vec2(88.0f, -40.0f)), 13.0f, 1, "Relay: Rainstorm"});
        plannedTotems.push_back({rotPt(glm::vec2(-78.0f, 74.0f)), 9.5f, 2, "Relay: Uplift"});
        passageXZ = rotPt(glm::vec2(114.0f, 64.0f));
    } else if (params.archetype == IslandArchetype::ShatteredArchipelago) {
        volcanoPos    = rotPt(glm::vec2(0.0f, -74.0f));
        calderaRadius = 18.5f * kS;
        r0 = rotPt(glm::vec2(0.0f, -44.0f));
        r1 = rotPt(glm::vec2(8.0f, -10.0f));
        r2 = rotPt(glm::vec2(0.0f, 24.0f));
        r3 = rotPt(glm::vec2(0.0f, 58.0f));
        plannedVillages.push_back({rotPt(glm::vec2(-88.0f, 30.0f)), rotPt(glm::vec2(-30.0f, 46.0f)), "West Strait Village"});
        plannedVillages.push_back({rotPt(glm::vec2(88.0f, 34.0f)),  rotPt(glm::vec2(30.0f, 46.0f)),  "East Strait Village"});
        plannedTotems.push_back({rotPt(glm::vec2(-90.0f, -56.0f)), 10.0f, 0, "Relay: Petrify"});
        plannedTotems.push_back({rotPt(glm::vec2(90.0f, -56.0f)),  10.0f, 1, "Relay: Rainstorm"});
        plannedTotems.push_back({rotPt(glm::vec2(0.0f, 94.0f)),    9.0f, 3, "Relay: Cryo-Lock"});
        passageXZ = rotPt(glm::vec2(0.0f, -118.0f));
    } else { // CraterCitadel
        volcanoPos    = rotPt(glm::vec2(0.0f, -6.0f));
        calderaRadius = 21.0f * kS;
        r0 = rotPt(glm::vec2(0.0f, 20.0f));
        r1 = rotPt(glm::vec2(26.0f, 40.0f));
        r2 = rotPt(glm::vec2(54.0f, 56.0f));
        r3 = rotPt(glm::vec2(74.0f, 80.0f));
        plannedVillages.push_back({rotPt(glm::vec2(94.0f, 44.0f)),  rotPt(glm::vec2(34.0f, 20.0f)),  "East Rim Citadel"});
        plannedVillages.push_back({rotPt(glm::vec2(-94.0f, 44.0f)), rotPt(glm::vec2(-34.0f, 20.0f)), "West Rim Citadel"});
        plannedVillages.push_back({rotPt(glm::vec2(0.0f, -110.0f)), rotPt(glm::vec2(0.0f, -50.0f)),  "North Rim Sanctuary"});
        plannedTotems.push_back({rotPt(glm::vec2(104.0f, -56.0f)),  10.5f, 0, "Relay: Petrify"});
        plannedTotems.push_back({rotPt(glm::vec2(-104.0f, -56.0f)), 10.5f, 2, "Relay: Uplift"});
        plannedTotems.push_back({rotPt(glm::vec2(0.0f, 110.0f)),    10.5f, 4, "Relay: Meteor"});
        passageXZ = rotPt(glm::vec2(118.0f, 88.0f));
    }

    const glm::vec2 valleyPos   = rotPt(glm::vec2(48.0f, 28.0f));
    const glm::vec2 capeWestPos = rotPt(glm::vec2(-84.0f, 28.0f));
    const glm::vec2 bayCenter   = rotPt(glm::vec2(-16.0f, 76.0f));
    const glm::vec2 islet1Pos   = rotPt(glm::vec2(128.0f + rng.NextRange(-8.0f, 8.0f), -44.0f + rng.NextRange(-8.0f, 8.0f)));
    const glm::vec2 islet2Pos   = rotPt(glm::vec2(-114.0f + rng.NextRange(-8.0f, 8.0f), 96.0f + rng.NextRange(-8.0f, 8.0f)));
    const glm::vec2 seaStackPos = rotPt(glm::vec2(96.0f + rng.NextRange(-6.0f, 6.0f), 104.0f + rng.NextRange(-6.0f, 6.0f)));

    // Pass 1: Procedural Archetype Heightfield (Massive 768m Open-World Continent)
    for (int iz = 0; iz < res; ++iz) {
        float wz = -halfSize + static_cast<float>(iz) * cellSize;
        for (int ix = 0; ix < res; ++ix) {
            float wx = -halfSize + static_cast<float>(ix) * cellSize;
            size_t idx = static_cast<size_t>(iz) * static_cast<size_t>(res) + static_cast<size_t>(ix);
            glm::vec2 wp(wx, wz);

            float warpX = (Fbm2D(wx * 0.0060f + 13.4f, wz * 0.0060f - 7.1f, params.seed + 11ULL, 4) - 0.5f) * 36.0f * kS;
            float warpZ = (Fbm2D(wx * 0.0060f - 9.2f, wz * 0.0060f + 19.7f, params.seed + 29ULL, 4) - 0.5f) * 36.0f * kS;
            glm::vec2 warped = wp + glm::vec2(warpX, warpZ);

            float edgeDist = std::max(std::abs(wx), std::abs(wz)) / halfSize;
            float edgeFade = (params.archetype == IslandArchetype::VolcanicCove || params.archetype == IslandArchetype::CanyonWaterfalls)
                ? (1.0f - SmoothStep(0.79f, 0.94f, edgeDist))
                : (1.0f - SmoothStep(0.74f, 0.91f, edgeDist));

            float landNoise = Fbm2D(wx * 0.0085f, wz * 0.0085f, params.seed + 101ULL, 5);
            float ridges    = RidgedFbm2D(wx * 0.0105f, wz * 0.0105f, params.seed + 211ULL, 5);
            float fineCrags = RidgedFbm2D(wx * 0.030f, wz * 0.030f, params.seed + 353ULL, 3);

            float glow = 0.0f;
            float elevation = params.seabedDepth;

            if (params.archetype == IslandArchetype::VolcanicCove) {
                float maskVolcano = smoothLobe(warped, volcanoPos, 196.0f * kS, 176.0f * kS);
                float maskValley  = smoothLobe(warped, valleyPos,  196.0f * kS, 164.0f * kS);
                float maskCape    = smoothLobe(warped, capeWestPos, 126.0f * kS, 112.0f * kS);
                float maskEast    = smoothLobe(warped, passageXZ, 136.0f * kS, 120.0f * kS);
                float maskWfMesa  = smoothLobe(warped, wfSpring, 78.0f * kS, 72.0f * kS);
                float maskMain    = std::clamp(std::max({maskVolcano, maskValley, maskCape, maskEast, maskWfMesa}), 0.0f, 1.0f);

                // Deep turquoise lagoon strait separating Sunlit Cove Village from Totem of Petrify (requires Sand Bridge!)
                float straitT = 0.0f;
                float dStrait = DistToSegment2D(wp, rotPt(glm::vec2(-38.0f, -12.0f)), rotPt(glm::vec2(-26.0f, 110.0f)), straitT);
                float straitCarve = 1.0f - SmoothStep(10.0f * kS, 24.0f * kS, dStrait);
                float bayDist = glm::length((wp - bayCenter) / (glm::vec2(52.0f, 44.0f) * kS));
                float bayCarve = 1.0f - SmoothStep(0.22f, 1.0f, bayDist);
                maskMain = std::clamp(maskMain - bayCarve * 0.56f - straitCarve * 0.85f, 0.0f, 1.0f);

                float maskIslet1 = smoothLobe(warped, islet1Pos, 54.0f * kS, 46.0f * kS);
                float maskIslet2 = smoothLobe(warped, islet2Pos, 46.0f * kS, 40.0f * kS);
                float maskStack  = smoothLobe(warped, seaStackPos, 28.0f * kS, 26.0f * kS);

                float mainBeachLift = std::pow(maskMain, 0.78f) * 14.5f;
                float mainHills     = SmoothStep(0.25f, 0.90f, maskMain) * (landNoise * 8.5f + ridges * 7.5f);
                float capeLift      = std::pow(maskCape, 1.05f) * (10.5f + ridges * 7.0f);
                // Stepped North-East Basalt Waterfall Mesa (+32m upper shelf -> +15m middle terrace -> gorge)
                float wfUpperShelf  = (1.0f - SmoothStep(18.0f * kS, 46.0f * kS, glm::length(wp - wfSpring))) * 24.0f;
                float wfMidTerrace  = (1.0f - SmoothStep(16.0f * kS, 42.0f * kS, glm::length(wp - wfTier1))) * 10.5f;
                float wfT = 0.0f;
                float dWf0 = DistToSegment2D(wp, wfSpring, wfTier1, wfT);
                float dWf1 = DistToSegment2D(wp, wfTier1, wfPool, wfT);
                float dWf2 = DistToSegment2D(wp, wfPool, wfMouth, wfT);
                float wfGorge = (1.0f - SmoothStep(4.5f * kS, 14.5f * kS, std::min({dWf0, dWf1, dWf2})));
                float isletElev     = std::pow(maskIslet1, 1.0f) * (15.0f + ridges * 9.0f)
                                    + std::pow(maskIslet2, 1.0f) * (12.5f + ridges * 7.5f)
                                    + std::pow(maskStack, 1.25f) * (16.5f + ridges * 8.5f);
                float volcanoElev   = EvalVolcanoCone(wp, volcanoPos, calderaRadius, params.maxElevation, r0, ridges, fineCrags, landNoise, glow);

                float shelfMask = std::clamp(maskMain * 1.65f + maskIslet1 * 1.4f + maskIslet2 * 1.4f + maskStack, 0.0f, 1.0f);
                float baseSeabed = Lerp(params.seabedDepth, -2.8f, SmoothStep(0.0f, 0.60f, shelfMask));
                elevation = baseSeabed + (mainBeachLift + mainHills + capeLift + wfUpperShelf + wfMidTerrace + isletElev + volcanoElev) * edgeFade
                          - wfGorge * 6.5f - straitCarve * 18.5f * edgeFade;
            } else if (params.archetype == IslandArchetype::AtollLagoon) {
                float rLagoon = glm::length(warped);
                float ringBand = std::exp(-std::pow((rLagoon - 104.0f * kS) / (40.0f * kS), 2.0f));
                float ang = std::atan2(warped.y, warped.x);
                float channelGap = SmoothStep(0.32f, 0.78f, std::sin(ang * 3.0f + 0.4f));
                float isletSouth = smoothLobe(warped, rotPt(glm::vec2(28.0f, 78.0f)), 80.0f * kS, 64.0f * kS);
                float isletWest  = smoothLobe(warped, rotPt(glm::vec2(-92.0f, 48.0f)), 64.0f * kS, 64.0f * kS);
                float isletEast  = smoothLobe(warped, rotPt(glm::vec2(96.0f, -34.0f)), 64.0f * kS, 64.0f * kS);
                float isletNW    = smoothLobe(warped, volcanoPos, 84.0f * kS, 76.0f * kS);

                float shelf = std::clamp(ringBand * 1.25f + isletSouth + isletWest + isletEast + isletNW, 0.0f, 1.0f);
                float baseSeabed = Lerp(params.seabedDepth, -2.4f, SmoothStep(0.05f, 0.62f, shelf));
                float reef = ringBand * (0.30f + 0.70f * channelGap) * (10.5f + landNoise * 5.2f);
                float lobes = std::max({isletSouth, isletWest, isletEast}) * (12.5f + ridges * 6.5f);
                float volElev = EvalVolcanoCone(wp, volcanoPos, calderaRadius, params.maxElevation * 0.78f, r0, ridges, fineCrags, landNoise, glow);

                float centerLagoon = 1.0f - SmoothStep(24.0f * kS, 66.0f * kS, rLagoon);
                elevation = baseSeabed + (reef + lobes + volElev) * edgeFade - centerLagoon * 4.5f;
            } else if (params.archetype == IslandArchetype::TwinCalderas) {
                float mA = smoothLobe(warped, volcanoPos,  128.0f * kS, 118.0f * kS);
                float mB = smoothLobe(warped, volcanoPosB, 128.0f * kS, 118.0f * kS);
                float mS = smoothLobe(warped, rotPt(glm::vec2(0.0f, 44.0f)), 154.0f * kS, 102.0f * kS);
                float maskMain = std::clamp(std::max({mA, mB, mS}), 0.0f, 1.0f);
                float bayCarve = 1.0f - SmoothStep(14.0f * kS, 48.0f * kS, glm::length(wp - rotPt(glm::vec2(0.0f, 94.0f))));
                maskMain = std::clamp(maskMain - bayCarve * 0.52f, 0.0f, 1.0f);

                float vA = EvalVolcanoCone(wp, volcanoPos,  calderaRadius,  params.maxElevation * 0.92f, r0, ridges, fineCrags, landNoise, glow);
                float vB = EvalVolcanoCone(wp, volcanoPosB, calderaRadiusB, params.maxElevation * 0.90f, breachSpotB, ridges, fineCrags, landNoise, glow);
                float baseSeabed = Lerp(params.seabedDepth, -3.0f, SmoothStep(0.0f, 0.62f, maskMain * 1.6f));
                elevation = baseSeabed + (std::pow(maskMain, 0.80f) * 14.8f + maskMain * (landNoise * 6.5f + ridges * 5.5f) + vA + vB) * edgeFade;
            } else if (params.archetype == IslandArchetype::CanyonWaterfalls) {
                float plateauMask = smoothLobe(warped, rotPt(glm::vec2(24.0f, -68.0f)), 162.0f * kS, 104.0f * kS);
                float valleyMask  = smoothLobe(warped, rotPt(glm::vec2(8.0f,  42.0f)),  178.0f * kS, 128.0f * kS);
                float westMask    = smoothLobe(warped, volcanoPos, 118.0f * kS, 108.0f * kS);
                float maskMain = std::clamp(std::max({plateauMask, valleyMask, westMask}), 0.0f, 1.0f);

                // 3-Tier Grand Canyon Super-Waterfall: +44m upper mountain lake -> +24m middle cliff -> +8m lower delta
                float upperTier   = SmoothStep(-18.0f * kS, -44.0f * kS, wp.y) * plateauMask * (30.0f + ridges * 7.5f);
                float middleTier  = SmoothStep(14.0f * kS, -14.0f * kS, wp.y)  * plateauMask * (15.5f + ridges * 4.5f);
                float volElev = EvalVolcanoCone(wp, volcanoPos, calderaRadius, params.maxElevation * 0.72f, rotPt(glm::vec2(-70.0f, -40.0f)), ridges, fineCrags, landNoise, glow);
                float baseSeabed = Lerp(params.seabedDepth, -3.0f, SmoothStep(0.0f, 0.6f, maskMain * 1.5f));
                elevation = baseSeabed + (std::pow(maskMain, 0.82f) * 13.5f + maskMain * (landNoise * 6.0f + ridges * 5.0f) + upperTier + middleTier + volElev) * edgeFade;
            } else if (params.archetype == IslandArchetype::ShatteredArchipelago) {
                float iNW = smoothLobe(warped, rotPt(glm::vec2(-88.0f, -56.0f)), 66.0f * kS, 62.0f * kS);
                float iNE = smoothLobe(warped, rotPt(glm::vec2( 88.0f, -56.0f)), 66.0f * kS, 62.0f * kS);
                float iSW = smoothLobe(warped, rotPt(glm::vec2(-86.0f,  36.0f)), 72.0f * kS, 66.0f * kS);
                float iSE = smoothLobe(warped, rotPt(glm::vec2( 86.0f,  36.0f)), 72.0f * kS, 66.0f * kS);
                float iN  = smoothLobe(warped, volcanoPos, 76.0f * kS, 70.0f * kS);
                float iS  = smoothLobe(warped, rotPt(glm::vec2(0.0f, 94.0f)), 58.0f * kS, 50.0f * kS);
                float islands = std::clamp(std::max({iNW, iNE, iSW, iSE, iN, iS}), 0.0f, 1.0f);

                float volElev = EvalVolcanoCone(wp, volcanoPos, calderaRadius, params.maxElevation * 0.80f, r0, ridges, fineCrags, landNoise, glow);
                float baseSeabed = Lerp(params.seabedDepth, -3.5f, SmoothStep(0.0f, 0.65f, islands * 1.45f));
                elevation = baseSeabed + (std::pow(islands, 0.84f) * 15.5f + islands * (landNoise * 6.5f + ridges * 7.5f) + volElev) * edgeFade;
            } else { // CraterCitadel
                float rDist = glm::length(warped);
                float outerRing = std::exp(-std::pow((rDist - 106.0f * kS) / (40.0f * kS), 2.0f));
                float centerMount = smoothLobe(warped, volcanoPos, 74.0f * kS, 74.0f * kS);
                float rimMask = std::clamp(std::max(outerRing, centerMount), 0.0f, 1.0f);
                float volElev = EvalVolcanoCone(wp, volcanoPos, calderaRadius, params.maxElevation * 0.96f, r0, ridges, fineCrags, landNoise, glow);
                float baseSeabed = Lerp(params.seabedDepth, -2.6f, SmoothStep(0.0f, 0.65f, rimMask * 1.5f));
                elevation = baseSeabed + (outerRing * (15.5f + landNoise * 6.5f + ridges * 8.5f) + centerMount * 9.5f + volElev) * edgeFade;
            }

            // Carve natural valley channel from r0 -> r3
            float t0 = 0.0f, t1 = 0.0f, t2 = 0.0f;
            float dSeg0 = DistToSegment2D(wp, r0, r1, t0);
            float dSeg1 = DistToSegment2D(wp, r1, r2, t1);
            float dSeg2 = DistToSegment2D(wp, r2, r3, t2);
            float dRiver = std::min({dSeg0, dSeg1, dSeg2});
            float riverW = (8.5f + 4.5f * SmoothStep(0.0f, 92.0f * kS, glm::length(wp - r0))) * kS;
            float rMask  = (1.0f - SmoothStep(riverW * 0.25f, riverW * 1.45f, dRiver)) * edgeFade;
            elevation -= rMask * (4.0f + 1.5f * SmoothStep(0.0f, 75.0f * kS, glm::length(wp - r0)));

            float dBasin = glm::length(wp - r2);
            float basinMask = (1.0f - SmoothStep(7.5f * kS, 22.0f * kS, dBasin)) * edgeFade;
            elevation -= basinMask * 2.0f;

            hf.craterGlow[idx] = std::clamp(glow, 0.0f, 1.0f);
            hf.riverMask[idx]  = std::clamp(std::max(rMask, basinMask * 0.75f), 0.0f, 1.0f);
            hf.heights[idx]    = elevation;
        }
    }

    // Pass 2: Grade open sunlit coastal terraces cleanly for every Village & Totem site
    auto gradeOpenTerrace = [&](const glm::vec2& center, float targetH, float flatRadius, float blendRadius) {
        for (int iz = 0; iz < res; ++iz) {
            float wz = -halfSize + static_cast<float>(iz) * cellSize;
            for (int ix = 0; ix < res; ++ix) {
                float wx = -halfSize + static_cast<float>(ix) * cellSize;
                float d = glm::length(glm::vec2(wx, wz) - center);
                if (d >= blendRadius) continue;
                size_t idx = static_cast<size_t>(iz) * res + ix;
                float w = 1.0f - SmoothStep(flatRadius, blendRadius, d);
                hf.heights[idx] = Lerp(hf.heights[idx], targetH, w);
            }
        }
    };

    for (const auto& pv : plannedVillages) {
        float h = std::max(hf.SampleHeight(pv.xz.x, pv.xz.y), 4.0f);
        gradeOpenTerrace(pv.xz, h, 15.0f, 30.0f);
    }
    for (const auto& pt : plannedTotems) {
        float h = std::max(hf.SampleHeight(pt.xz.x, pt.xz.y), pt.minH);
        gradeOpenTerrace(pt.xz, h, 8.0f, 18.0f);
    }
    {
        float ph = std::max(hf.SampleHeight(passageXZ.x, passageXZ.y), 8.5f);
        gradeOpenTerrace(passageXZ, ph, 7.5f, 16.0f);
    }

    // Pass 3: Recompute normals, partition Bedrock vs mobile Sand layer, & populate initial Vegetation
    float minH = 1e9f;
    float maxH = -1e9f;
    double sumH = 0.0;
    float edgeMax = -1e9f;
    size_t landCells = 0;
    uint32_t nanCount = 0;
    uint64_t hash = 14695981039346656037ULL;

    for (int iz = 0; iz < res; ++iz) {
        int zm = std::max(iz - 1, 0);
        int zp = std::min(iz + 1, res - 1);
        float wz = -halfSize + static_cast<float>(iz) * cellSize;
        for (int ix = 0; ix < res; ++ix) {
            float wx = -halfSize + static_cast<float>(ix) * cellSize;
            size_t idx = static_cast<size_t>(iz) * res + ix;
            float h = hf.heights[idx];
            if (!std::isfinite(h)) {
                ++nanCount;
                h = params.seabedDepth;
                hf.heights[idx] = h;
            }

            minH = std::min(minH, h);
            maxH = std::max(maxH, h);
            sumH += static_cast<double>(h);
            if (h > params.seaLevel) ++landCells;
            if (ix == 0 || ix == res - 1 || iz == 0 || iz == res - 1) {
                edgeMax = std::max(edgeMax, h);
            }

            int xm = std::max(ix - 1, 0);
            int xp = std::min(ix + 1, res - 1);
            float hL = hf.heights[static_cast<size_t>(iz) * res + xm];
            float hR = hf.heights[static_cast<size_t>(iz) * res + xp];
            float hD = hf.heights[static_cast<size_t>(zm) * res + ix];
            float hU = hf.heights[static_cast<size_t>(zp) * res + ix];
            float dx = static_cast<float>(xp - xm) * cellSize;
            float dz = static_cast<float>(zp - zm) * cellSize;
            glm::vec3 n = glm::normalize(glm::vec3(-(hR - hL) / dx, 1.0f, -(hU - hD) / dz));
            hf.normals[idx] = n;

            float slope = 1.0f - n.y;
            // Deep gatherable Golden Sand Dunes & Fertile Valley Soil across beaches, plains, and gentle ridges!
            float gatherZone = SmoothStep(-5.0f, 0.8f, h) * (1.0f - SmoothStep(18.0f, 38.0f, h)) * (1.0f - SmoothStep(0.22f, 0.56f, slope));
            float duneFbm    = Fbm2D(wx * 0.025f, wz * 0.025f, params.seed + 501ULL, 3);
            float sandDepth  = gatherZone * (4.2f + 4.8f * duneFbm);
            hf.sand[idx]     = std::max(sandDepth, 0.0f);
            hf.bedrock[idx]  = h - hf.sand[idx];

            float veg = SmoothStep(3.4f, 7.2f, h) * (1.0f - SmoothStep(19.0f, 30.0f, h))
                      * (1.0f - SmoothStep(0.12f, 0.30f, slope))
                      * SmoothStep(0.32f, 0.68f, duneFbm)
                      * (1.0f - hf.craterGlow[idx]);
            for (const auto& pv : plannedVillages) {
                if (glm::length(glm::vec2(wx, wz) - pv.xz) < 7.5f) veg *= 0.25f;
            }
            for (const auto& pt : plannedTotems) {
                if (glm::length(glm::vec2(wx, wz) - pt.xz) < 7.5f) veg *= 0.10f;
            }
            hf.vegInit[idx] = std::clamp(veg, 0.0f, 1.0f);

            int32_t q = static_cast<int32_t>(std::round(h * 1000.0f));
            hash ^= static_cast<uint64_t>(static_cast<uint32_t>(q));
            hash *= 1099511628211ULL;
        }
    }

    // Build finalized VillageSite & TotemSite lists
    hf.stats.villages.clear();
    for (const auto& pv : plannedVillages) {
        float vh = hf.SampleHeight(pv.xz.x, pv.xz.y);
        glm::vec2 dirToBay = glm::normalize(pv.bayTarget - pv.xz);
        glm::vec3 pierPos(pv.xz.x + dirToBay.x * 22.0f, params.seaLevel, pv.xz.y + dirToBay.y * 22.0f);
        for (float dist = 12.0f; dist <= 44.0f; dist += 0.8f) {
            glm::vec2 p = pv.xz + dirToBay * dist;
            if (hf.SampleHeight(p.x, p.y) < params.seaLevel + 0.35f) {
                pierPos = glm::vec3(p.x, params.seaLevel, p.y);
                break;
            }
        }
        float pierYaw = std::atan2(dirToBay.x, dirToBay.y);
        hf.stats.villages.push_back(VillageSite{
            glm::vec3(pv.xz.x, vh, pv.xz.y),
            pierPos,
            pierYaw,
            pv.name
        });
    }

    hf.stats.totems.clear();
    for (const auto& pt : plannedTotems) {
        float th = hf.SampleHeight(pt.xz.x, pt.xz.y);
        hf.stats.totems.push_back(TotemSite{
            glm::vec3(pt.xz.x, th, pt.xz.y),
            pt.powerSlot,
            PowerCrystalColor(pt.powerSlot),
            pt.name
        });
    }

    // Scatter interactive Hydro-Pods (water) & Ember-Pods (fire) across ridges & valleys
    hf.stats.naturePods.clear();
    for (int p = 0; p < 6; ++p) {
        float ang = (static_cast<float>(p) / 6.0f) * 6.2831853f + 0.4f;
        float rad = ((p % 2 == 0) ? 72.0f : 112.0f) * kS;
        glm::vec2 pxz = rotPt(glm::vec2(std::cos(ang) * (rad / kS), std::sin(ang) * (rad / kS)));
        float ph = hf.SampleHeight(pxz.x, pxz.y);
        if (ph > 2.5f && ph < 46.0f) {
            hf.stats.naturePods.push_back(NaturePodSite{glm::vec3(pxz.x, ph, pxz.y), static_cast<uint32_t>(p % 2)});
        }
    }

    // Scatter biome-aware MDI tropical palm trees, coastal bushes, & volcanic basalt boulders
    hf.foliage.reserve(1700);
    Rng fRng(params.seed ^ 0x9E3779B97F4A7C15ULL);
    for (int attempt = 0; attempt < 11000 && hf.foliage.size() < 1650; ++attempt) {
        float wx = fRng.NextRange(-halfSize * 0.82f, halfSize * 0.82f);
        float wz = fRng.NextRange(-halfSize * 0.82f, halfSize * 0.82f);
        float h = hf.SampleHeight(wx, wz);
        if (h < 1.2f || h > 44.0f) continue;

        glm::vec3 n = hf.SampleNormal(wx, wz);
        float slope = 1.0f - n.y;
        glm::vec2 wp(wx, wz);

        bool tooClose = false;
        for (const auto& vs : hf.stats.villages) {
            if (glm::length(wp - glm::vec2(vs.center.x, vs.center.z)) < 20.0f ||
                glm::length(wp - glm::vec2(vs.pierPos.x, vs.pierPos.z)) < 11.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) continue;
        for (const auto& ts : hf.stats.totems) {
            if (glm::length(wp - glm::vec2(ts.pos.x, ts.pos.z)) < 14.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose || glm::length(wp - passageXZ) < 13.0f) continue;
        if (glm::length(wp - volcanoPos) < calderaRadius * 1.25f) continue;
        if (hasSecondVolcano && glm::length(wp - volcanoPosB) < calderaRadiusB * 1.25f) continue;

        float yaw = fRng.NextRange(0.0f, 6.2831853f);

        if (h >= 2.2f && h <= 24.0f && slope < 0.24f && fRng.NextFloat01() < 0.36f) {
            hf.foliage.push_back(FoliagePlacement{
                glm::vec3(wx, h - 0.15f, wz), yaw, fRng.NextRange(0.55f, 0.90f), 0u
            });
        } else if (h >= 2.4f && h <= 26.0f && slope < 0.28f && fRng.NextFloat01() < 0.52f) {
            hf.foliage.push_back(FoliagePlacement{
                glm::vec3(wx, h - 0.10f, wz), yaw, fRng.NextRange(0.75f, 1.30f), 1u
            });
        } else if (slope < 0.28f && (h < 3.0f || h > 20.0f)) {
            if (fRng.NextFloat01() < 0.28f) {
                hf.foliage.push_back(FoliagePlacement{
                    glm::vec3(wx, h - 0.45f, wz), yaw, fRng.NextRange(0.75f, 1.55f), 2u
                });
            }
        }
    }

    auto maxSlopeInRadius = [&](const glm::vec2& center, float radius) {
        float maxS = 0.0f;
        for (int iz = 0; iz < res; ++iz) {
            float wz = -halfSize + static_cast<float>(iz) * cellSize;
            for (int ix = 0; ix < res; ++ix) {
                float wx = -halfSize + static_cast<float>(ix) * cellSize;
                if (glm::length(glm::vec2(wx, wz) - center) <= radius) {
                    size_t idx = static_cast<size_t>(iz) * res + ix;
                    maxS = std::max(maxS, 1.0f - hf.normals[idx].y);
                }
            }
        }
        return maxS;
    };

    hf.stats.minHeight = minH;
    hf.stats.maxHeight = maxH;
    hf.stats.meanHeight = static_cast<float>(sumH / static_cast<double>(count));
    hf.stats.edgeMaxHeight = edgeMax;
    hf.stats.landFraction = static_cast<float>(landCells) / static_cast<float>(count);
    hf.stats.villageSlopeMax = maxSlopeInRadius(plannedVillages.front().xz, 9.5f);
    hf.stats.totemSlopeMax   = maxSlopeInRadius(plannedTotems.front().xz, 4.0f);
    hf.stats.nanCount = nanCount;
    hf.stats.deterministicHash = hash;
    hf.stats.calderaCenter  = glm::vec3(volcanoPos.x, hf.SampleHeight(volcanoPos.x, volcanoPos.y), volcanoPos.y);
    hf.stats.calderaRadius  = calderaRadius;
    hf.stats.breachSpot     = glm::vec3(r0.x, hf.SampleHeight(r0.x, r0.y), r0.y);
    hf.stats.calderaCenterB = glm::vec3(volcanoPosB.x, hf.SampleHeight(volcanoPosB.x, volcanoPosB.y), volcanoPosB.y);
    hf.stats.calderaRadiusB = calderaRadiusB;
    hf.stats.breachSpotB    = glm::vec3(breachSpotB.x, hf.SampleHeight(breachSpotB.x, breachSpotB.y), breachSpotB.y);
    hf.stats.hasSecondVolcano = hasSecondVolcano;
    hf.stats.hasSpringShrine  = hasSpringShrine;
    hf.stats.villageSpot = hf.stats.villages.front().center;
    hf.stats.pierSpot    = hf.stats.villages.front().pierPos;
    hf.stats.pierYawRad  = hf.stats.villages.front().pierYawRad;
    hf.stats.totemSpot   = hf.stats.totems.front().pos;
    hf.stats.springSpot  = glm::vec3(wfSpring.x, hf.SampleHeight(wfSpring.x, wfSpring.y), wfSpring.y);
    hf.stats.basinSpot   = glm::vec3(r2.x, hf.SampleHeight(r2.x, r2.y), r2.y);
    hf.stats.passageSpot = glm::vec3(passageXZ.x, hf.SampleHeight(passageXZ.x, passageXZ.y), passageXZ.y);

    return hf;
}

float IslandHeightfield::SampleHeight(float worldX, float worldZ) const noexcept {
    if (heights.empty() || params.gridResolution < 2) return 0.0f;
    const int res = params.gridResolution;
    const float halfSize = params.worldSize * 0.5f;
    float u = std::clamp((worldX + halfSize) / params.worldSize, 0.0f, 1.0f) * static_cast<float>(res - 1);
    float v = std::clamp((worldZ + halfSize) / params.worldSize, 0.0f, 1.0f) * static_cast<float>(res - 1);

    int x0 = std::min(static_cast<int>(u), res - 2);
    int z0 = std::min(static_cast<int>(v), res - 2);
    float fx = u - static_cast<float>(x0);
    float fz = v - static_cast<float>(z0);

    float h00 = heights[static_cast<size_t>(z0) * res + x0];
    float h10 = heights[static_cast<size_t>(z0) * res + x0 + 1];
    float h01 = heights[static_cast<size_t>(z0 + 1) * res + x0];
    float h11 = heights[static_cast<size_t>(z0 + 1) * res + x0 + 1];

    return Lerp(Lerp(h00, h10, fx), Lerp(h01, h11, fx), fz);
}

glm::vec3 IslandHeightfield::SampleNormal(float worldX, float worldZ) const noexcept {
    if (normals.empty() || params.gridResolution < 2) return glm::vec3(0.0f, 1.0f, 0.0f);
    const int res = params.gridResolution;
    const float halfSize = params.worldSize * 0.5f;
    int ix = std::clamp(static_cast<int>(std::round(((worldX + halfSize) / params.worldSize) * (res - 1))), 0, res - 1);
    int iz = std::clamp(static_cast<int>(std::round(((worldZ + halfSize) / params.worldSize) * (res - 1))), 0, res - 1);
    return normals[static_cast<size_t>(iz) * res + ix];
}

} // namespace primordia::sim
