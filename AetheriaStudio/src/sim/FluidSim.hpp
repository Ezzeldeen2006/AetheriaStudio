#pragma once

#include "core/Config.hpp"
#include "rhi/GLHandles.hpp"
#include "rhi/GpuProfiler.hpp"
#include "rhi/GpuTypes.hpp"
#include "rhi/ShaderManager.hpp"
#include "sim/IslandGenerator.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace primordia::sim {

struct FluidMetrics {
    double totalVolumeM3 = 0.0;
    double initialVolumeM3 = 0.0;
    double volumeDriftPct = 0.0;
    double lavaVolumeM3 = 0.0;
    uint32_t wetCellCount = 0;
    uint32_t nanCellCount = 0;
    uint32_t obsidianCells = 0;
    uint32_t fireCells = 0;
    uint32_t vegCells = 0;
    uint32_t reactEvents = 0;
    float maxDepthM = 0.0f;
    float maxSpeedMs = 0.0f;
    uint64_t simTicks = 0;
    bool valid = false;
};

// OpenGL 4.6 compute-shader multi-layer elemental simulation:
//   - BedrockHeight (R32F) + mobile SandHeight (R32F ping-pong) + ObsidianMask/Heat (RG16F)
//   - WaterHeight (R32F ping-pong) + WaterFlux (RGBA32F ping-pong) + WaterVel (RG16F)
//   - LavaHeightTemp (RG32F ping-pong) + LavaFlux (RGBA32F ping-pong) + LavaVel (RG16F)
//   - VegFireWet (RGBA16F ping-pong)
//   - 3-stage Soliton Tsunami generator (drawback -> curved sech^2 surge -> free run-up)
//   - Double-buffered persistently mapped stall-free async GPU metrics readback.
class FluidSim {
public:
    static constexpr int kSubstepsPerTick = 4;

    bool Initialize(rhi::ShaderManager& shaders);
    void Shutdown();

    void LoadIsland(const IslandHeightfield& hf, bool fillOcean = true);
    void ResetWater(bool fillOcean = true);

    void StepTick(const RenderConfig& config, rhi::ShaderManager& shaders);
    void DispatchAsyncMetrics(rhi::ShaderManager& shaders);
    void PollAsyncMetrics();
    // Called strictly once after a headless run exits to flush final exact verification stats.
    FluidMetrics FlushFinalMetrics(rhi::ShaderManager& shaders);

    void QueueWaterDrop(float worldX, float worldZ, float radius, float addedHeight);
    void QueueLavaDrop(float worldX, float worldZ, float radius, float addedHeight);
    void QueueTotemPower(int powerId, float worldX, float worldZ, float radius);
    void SetBrushCommand(const rhi::BrushUBO& brush) noexcept { pendingBrush_ = brush; }
    void TriggerTsunami(int edge, float waveHeight, int surgeTicks = 135);
    void CaptureBaselineVolume(rhi::ShaderManager& shaders);

    int GridResolution() const noexcept { return gridRes_; }
    float WorldSize() const noexcept { return worldSize_; }
    float SeaLevel() const noexcept { return seaLevel_; }

    GLuint BedrockTextureId() const noexcept { return bedrockH_.Id(); }
    GLuint SandTextureId() const noexcept { return sandH_[sandIdx_].Id(); }
    GLuint ObsidianTextureId() const noexcept { return obsidian_.Id(); }
    GLuint WaterTextureId() const noexcept { return waterH_[waterIdx_].Id(); }
    GLuint WaterFluxTextureId() const noexcept { return waterFlux_[waterIdx_].Id(); }
    GLuint WaterVelTextureId() const noexcept { return waterVel_.Id(); }
    GLuint LavaTextureId() const noexcept { return lavaHT_[lavaIdx_].Id(); }
    GLuint LavaFluxTextureId() const noexcept { return lavaFlux_[lavaIdx_].Id(); }
    GLuint LavaVelTextureId() const noexcept { return lavaVel_.Id(); }
    GLuint VegFireWetTextureId() const noexcept { return vegFireWet_[vegIdx_].Id(); }
    GLuint ParticleSsboId() const noexcept { return ssboParticles_.Id(); }
    GLuint ParticleMetaSsboId() const noexcept { return ssboParticleMeta_.Id(); }
    GLuint ProbesSsboId() const noexcept { return ssboProbes_.Id(); }
    GLuint MinimapTextureId() const noexcept { return minimapTex_.Id(); }
    GLuint UboId() const noexcept { return uboFluid_.Id(); }
    GLuint BrushUboId() const noexcept { return uboBrush_.Id(); }
    bool HasSecondVolcano() const noexcept { return hasSecondVolcano_; }
    bool HasSpringShrine() const noexcept { return hasSpringShrine_; }

    const FluidMetrics& Metrics() const noexcept { return metrics_; }
    bool HasValidReadback() const noexcept { return hasValidReadback_; }
    const rhi::SimProbesGPU& LatestProbes() const noexcept { return latestProbes_; }
    int TsunamiPhase() const noexcept { return tsunamiPhase_; } // 0=off, 1=drawback, 2=surge
    float TsunamiProgress() const noexcept { return tsunamiProgress_; }
    bool IsTsunamiActive() const noexcept { return tsunamiPhase_ != 0; }
    int TsunamiEdge() const noexcept { return tsunamiEdge_; }

private:
    void UploadFluidUbo(const RenderConfig& config, bool includeWaterDrop, bool includeLavaDrop);
    void DecodeMetrics(const rhi::SimMetricsGPU& raw);

    int gridRes_ = 512;
    float worldSize_ = 300.0f;
    float seaLevel_ = 0.0f;
    glm::vec2 springXZ_{0.0f, 0.0f};
    glm::vec2 breachXZ_{0.0f, 0.0f};
    glm::vec2 calderaXZ_{0.0f, 0.0f};
    glm::vec2 calderaB_XZ_{0.0f, 0.0f};
    glm::vec2 breachB_XZ_{0.0f, 0.0f};
    glm::vec2 hearthXZ_{0.0f, 0.0f};
    float calderaRadius_ = 11.0f;
    float calderaRadiusB_ = 11.0f;
    bool hasSecondVolcano_ = false;
    bool hasSpringShrine_ = false;
    std::array<glm::vec4, 4> villageCenters_{};
    rhi::Texture minimapTex_;
    std::vector<float> cachedBedrock_;
    std::vector<float> cachedSand_;
    std::vector<float> cachedCraterGlow_;
    std::vector<float> cachedVegInit_;

    int waterIdx_ = 0;
    int sandIdx_ = 0;
    int lavaIdx_ = 0;
    int vegIdx_ = 0;
    uint64_t simTicks_ = 0;

    rhi::Texture bedrockH_;
    std::array<rhi::Texture, 2> sandH_;
    rhi::Texture obsidian_;
    std::array<rhi::Texture, 2> waterH_;
    std::array<rhi::Texture, 2> waterFlux_;
    rhi::Texture waterVel_;
    std::array<rhi::Texture, 2> lavaHT_;
    std::array<rhi::Texture, 2> lavaFlux_;
    rhi::Texture lavaVel_;
    std::array<rhi::Texture, 2> vegFireWet_;

    rhi::Buffer uboFluid_;
    rhi::Buffer uboBrush_;
    rhi::Buffer ssboMetrics_;
    rhi::Buffer ssboParticles_;
    rhi::Buffer ssboParticleMeta_;
    rhi::Buffer ssboProbes_;

    // Double-buffered persistently mapped async readback ring (GEMINI.md Rule #4)
    std::array<rhi::Buffer, 2> readbackBuf_;
    std::array<const rhi::SimMetricsGPU*, 2> readbackPtr_{nullptr, nullptr};
    std::array<rhi::Buffer, 2> probeReadbackBuf_;
    std::array<const rhi::SimProbesGPU*, 2> probeReadbackPtr_{nullptr, nullptr};
    std::array<GLsync, 2> readbackFence_{nullptr, nullptr};
    int readbackWriteIdx_ = 0;
    bool hasValidReadback_ = false;

    // Queued one-shot drops, Breath brush command, Totem Powers, & 3-stage Soliton Tsunami state machine
    rhi::BrushUBO pendingBrush_{};
    rhi::SimProbesGPU latestProbes_{};
    std::vector<glm::vec4> pendingPowers_; // (worldX, worldZ, radius, powerId)
    bool hasPendingDrop_ = false;
    glm::vec4 pendingDrop_{0.0f, 0.0f, 10.0f, 0.0f};
    bool hasPendingLavaDrop_ = false;
    glm::vec4 pendingLavaDrop_{0.0f, 0.0f, 10.0f, 0.0f};
    int tsunamiEdge_ = 3;
    float tsunamiHeight_ = 7.5f;
    int tsunamiPhase_ = 0;         // 0=off, 1=drawback, 2=soliton surge
    int tsunamiPhaseTick_ = 0;
    int tsunamiDrawbackTicks_ = 80;
    int tsunamiSurgeTicks_ = 135;
    float tsunamiProgress_ = 0.0f;
    float waterAnimTime_ = 0.0f;

    FluidMetrics metrics_;
    bool baselineCaptured_ = false;
    bool initialized_ = false;
};

} // namespace primordia::sim
