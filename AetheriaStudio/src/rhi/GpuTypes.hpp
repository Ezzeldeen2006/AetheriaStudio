#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace primordia::rhi {

// Strict std140 / std430 contract (GEMINI.md Rule #2):
// Zero vec3 or mat3 members. Every struct is 16-byte aligned and a multiple of 16 bytes.

struct alignas(16) CameraUBO {
    glm::mat4 view{1.0f};
    glm::mat4 proj{1.0f};
    glm::mat4 viewProj{1.0f};
    glm::mat4 invViewProj{1.0f};
    glm::vec4 cameraPosNear{0.0f, 0.0f, 0.0f, 0.25f};          // xyz = pos, w = near
    glm::vec4 viewportFarTime{1280.0f, 720.0f, 1400.0f, 0.0f}; // xy = size, z = far, w = simTime
    glm::vec4 frustumPlanes[6]{};                              // xyz = inward normal, w = d
};
static_assert(sizeof(CameraUBO) % 16 == 0, "CameraUBO must be 16-byte aligned");

struct alignas(16) LightingUBO {
    glm::mat4 lightSpaceMatrices[4]{glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)};
    glm::vec4 cascadeSplits{30.0f, 90.0f, 230.0f, 650.0f};
    glm::vec4 sunDirIntensity{0.4f, 0.7f, 0.5f, 4.4f};         // xyz = direction TO sun, w = intensity
    glm::vec4 sunColor{1.0f, 0.94f, 0.84f, 1.0f};              // rgb = linear color, w = enableCSM
    glm::vec4 skyZenith{0.09f, 0.27f, 0.58f, 0.0005f};         // rgb = zenith, w = shadowBiasBase
    glm::vec4 skyHorizon{0.55f, 0.72f, 0.88f, 0.0018f};        // rgb = horizon, w = shadowSlopeBias
    glm::vec4 groundAmbient{0.07f, 0.06f, 0.05f, 0.0f};        // rgb = ground bounce, w = seaLevel
    glm::vec4 featureFlags{1.0f, 1.0f, 1.0f, 2.0f};            // x = enableIBL, y = enableGTAO, z = enableVolumetrics, w = qualityTier (0..3)
};
static_assert(sizeof(LightingUBO) % 16 == 0, "LightingUBO must be 16-byte aligned");

struct alignas(16) ObjectUBO {
    glm::mat4 model{1.0f};
    glm::vec4 baseColorRough{0.7f, 0.7f, 0.7f, 0.6f};          // rgb = linear albedo, w = roughness
    glm::vec4 emissiveMetal{0.0f, 0.0f, 0.0f, 0.0f};           // rgb = linear emissive, w = metallic
    glm::uvec4 entityFlags{0u, 0u, 0u, 0u};                    // x = entityId, y = materialMode, z = extraFlags, w = subMeshTag
};
static_assert(sizeof(ObjectUBO) % 16 == 0, "ObjectUBO must be 16-byte aligned");

struct alignas(16) PostFxUBO {
    glm::vec4 params{1.0f, 1.0f, 0.0f, 0.0f};                  // x = exposure, y = enableAgX, z = debugViewMode, w = csmSliceIndex
    glm::vec4 nearFarBloom{0.25f, 1400.0f, 1.0f, 0.045f};      // x = near, y = far, z = enableBloom, w = bloomMix
    glm::vec4 cinematicFx{1.0f, 0.0f, 0.0f, 0.45f};            // x = visorOpen, y = glitchAmt, z = lightningFlash, w = boltAzimuth
};
static_assert(sizeof(PostFxUBO) % 16 == 0, "PostFxUBO must be 16-byte aligned");

struct alignas(16) FluidSimUBO {
    glm::vec4 gridParams{512.0f, 300.0f, 300.0f / 511.0f, 0.0f}; // x = gridRes, y = worldSize, z = cellSize, w = seaLevel
    glm::vec4 physParams{1.0f / 240.0f, 9.81f, 2.2f, 0.9975f};   // x = subDt, y = gravity, z = pipeArea, w = fluxDamping
    glm::vec4 springParams{0.0f, 0.0f, 5.5f, 0.0f};              // xy = springWorldXZ, z = radius, w = rate (m/s)
    glm::vec4 dropParams{0.0f, 0.0f, 10.0f, 0.0f};               // xy = dropWorldXZ, z = radius, w = addedHeight
    glm::vec4 tsunamiParams{0.0f, 0.0f, 0.0f, 0.0f};             // x = edge(0..3), y = waveHeight, z = phase(0=off,1=drawback,2=surge), w = closedBasin
    glm::vec4 tsunamiWave{0.0f, 0.0f, 0.0f, 0.0f};               // x = progress[0..1], y = stillWaterFactor[0..1], z = rainRate, w = simTime
    glm::vec4 volcanoParams{0.0f, 0.0f, 11.0f, 0.0f};            // xy = calderaXZ, z = ventRadius, w = eruptionRate (m/s)
    glm::vec4 lavaPhys{0.55f, 1200.0f, 18.0f, 0.78f};            // x = lavaPipeArea, y = eruptTempC, z = coolRateC/s, w = reactRate
    glm::vec4 lavaDropParams{0.0f, 0.0f, 10.0f, 0.0f};           // xy = dropWorldXZ, z = radius, w = addedLavaHeight
    glm::vec4 emitterPosXZ{0.0f, 0.0f, 0.0f, 0.0f};              // xy = breachWorldXZ, zw = hearthWorldXZ
    glm::vec4 volcanoParamsB{0.0f, 0.0f, 11.0f, 0.0f};           // xy = caldera2XZ, z = radius2, w = eruptionRate2 (m/s)
    glm::vec4 breachPosB{0.0f, 0.0f, 0.0f, 0.0f};                // xy = breach2XZ, zw = spring2XZ
    glm::vec4 villageCenters[4]{};                               // xy = villageXZ, z = active(1/0), w = reserved
};
static_assert(sizeof(FluidSimUBO) % 16 == 0, "FluidSimUBO must be 16-byte aligned");

struct alignas(16) BrushUBO {
    glm::vec4 cursorPosRad{0.0f, 0.0f, 12.0f, 0.0f};             // xy = worldXZ, z = radius, w = mode (0=off,1=inhale,2=exhale,3..6=totems)
    glm::vec4 matAmount{0.0f, 0.0f, 0.0f, 0.0f};                 // x = material(0=auto,1=sand,2=water,3=lava), y = rate, z = carriedTemp, w = dt
};
static_assert(sizeof(BrushUBO) % 16 == 0, "BrushUBO must be 16-byte aligned");

struct alignas(16) SimMetricsGPU {
    uint32_t volumeLo = 0;         // 64-bit fixed-point sum of water volume in 1e-3 m^3
    uint32_t volumeHi = 0;
    uint32_t wetCellCount = 0;
    uint32_t nanCellCount = 0;
    uint32_t maxDepthMm = 0;
    uint32_t maxSpeedMm = 0;
    uint32_t lavaVolLiters = 0;    // total molten lava volume in liters
    uint32_t obsidianCells = 0;    // count of solidified obsidian cells
    uint32_t fireCells = 0;        // count of actively burning cells
    uint32_t vegCells = 0;         // count of vegetated cells
    uint32_t reactEvents = 0;      // lava+water reaction intensity this frame (drives steam audio!)
    uint32_t pad0 = 0;
};
static_assert(sizeof(SimMetricsGPU) % 16 == 0, "SimMetricsGPU must be 16-byte aligned");

struct alignas(16) InstanceDataGPU {
    glm::mat4 model{1.0f};
    glm::vec4 boundsSphere{0.0f, 0.0f, 0.0f, 4.0f};              // xyz = world center, w = bounding radius
    glm::vec4 colorParams{1.0f, 1.0f, 1.0f, 0.65f};              // rgb = tint, w = roughness
    glm::uvec4 meta{0u, 0u, 0u, 0u};                             // x = meshBucket (0=palm,1=bush,2=rock), y = entityId, z = swayFlag, w = reserved
};
static_assert(sizeof(InstanceDataGPU) % 16 == 0, "InstanceDataGPU must be 16-byte aligned");

struct alignas(16) DrawElementsIndirectCmd {
    uint32_t count = 0;
    uint32_t instanceCount = 0;
    uint32_t firstIndex = 0;
    int32_t  baseVertex = 0;
    uint32_t baseInstance = 0;
    uint32_t pad0 = 0;
    uint32_t pad1 = 0;
    uint32_t pad2 = 0;
};
// Note: Standard OpenGL DrawElementsIndirectCommand is tightly packed 20 bytes (5 uint32_t).
struct DrawElementsIndirectCmdTight {
    uint32_t count = 0;
    uint32_t instanceCount = 0;
    uint32_t firstIndex = 0;
    int32_t  baseVertex = 0;
    uint32_t baseInstance = 0;
};
static_assert(sizeof(DrawElementsIndirectCmdTight) == 20, "MDI command must be 20 bytes");

struct alignas(16) ParticleGPU {
    glm::vec4 posLife{0.0f, -1000.0f, 0.0f, 0.0f};               // xyz = worldPos, w = life remaining (<=0 dead)
    glm::vec4 velMaxLife{0.0f, 0.0f, 0.0f, 1.0f};                // xyz = velocity, w = maxLife
    glm::vec4 colorSize{1.0f, 1.0f, 1.0f, 1.0f};                 // rgb = color/emission, w = baseSize
    glm::vec4 typeDrag{0.0f, 0.5f, 0.0f, 0.0f};                  // x = kind(0=steam,1=ember,2=spray,3=breath,4=fire), y = drag, z = gravity, w = seed
};
static_assert(sizeof(ParticleGPU) % 16 == 0, "ParticleGPU must be 16-byte aligned");

struct alignas(16) SimProbesGPU {
    glm::vec4 cursorSample{0.0f};                                // x = groundH, y = sandH, z = waterH, w = lavaH
    glm::vec4 villageHazards[4]{};                               // x = waterH, y = lavaH, z = fire, w = groundH
    uint32_t  walkMaskBits[128]{};                               // 64x64 walkability bitmask (4096 bits)
};
static_assert(sizeof(SimProbesGPU) % 16 == 0, "SimProbesGPU must be 16-byte aligned");

struct alignas(16) AnimAgentGPU {
    glm::vec4 posYaw{0.0f};                                      // xyz = worldPos, w = yawRad
    glm::vec4 scaleAnim{1.0f};                                   // x = scale, y = animPhase, z = animState(0=idle,1=walk,2=dance,3=panic,4=canoe,5=bird,6=crystal), w = torchGlow
    glm::vec4 tintParam{1.0f};                                   // rgb = tribe/element color, w = pitchOrBankRad
};
static_assert(sizeof(AnimAgentGPU) % 16 == 0, "AnimAgentGPU must be 16-byte aligned");

} // namespace primordia::rhi
