#include "sim/FluidSim.hpp"

#include "core/Log.hpp"
#include "core/TimeStep.hpp"
#include "rhi/Bindings.hpp"

#include <algorithm>
#include <cmath>

namespace primordia::sim {

bool FluidSim::Initialize(rhi::ShaderManager& shaders) {
    bool ok = true;
    ok &= shaders.RegisterCompute("water_source", "sim/water_source.comp");
    ok &= shaders.RegisterCompute("water_flux", "sim/water_flux.comp");
    ok &= shaders.RegisterCompute("water_height_vel", "sim/water_height_vel.comp");
    ok &= shaders.RegisterCompute("lava_source", "sim/lava_source.comp");
    ok &= shaders.RegisterCompute("lava_flux", "sim/lava_flux.comp");
    ok &= shaders.RegisterCompute("lava_height_vel", "sim/lava_height_vel.comp");
    ok &= shaders.RegisterCompute("lava_water_react", "sim/lava_water_react.comp");
    ok &= shaders.RegisterCompute("breath_brush", "sim/breath_brush.comp");
    ok &= shaders.RegisterCompute("sand_erosion", "sim/sand_erosion.comp");
    ok &= shaders.RegisterCompute("veg_fire", "sim/veg_fire.comp");
    ok &= shaders.RegisterCompute("totem_power", "sim/totem_power.comp");
    ok &= shaders.RegisterCompute("gameplay_probes", "sim/gameplay_probes.comp");
    ok &= shaders.RegisterCompute("particles_sim", "sim/particles_sim.comp");
    ok &= shaders.RegisterCompute("sim_metrics", "sim/sim_metrics.comp");
    ok &= shaders.RegisterCompute("minimap", "compute/minimap.comp");
    if (!ok) {
        Logger::Instance().Error("Failed to compile one or more FluidSim/Lava/Breath/Particle compute shaders");
        return false;
    }

    uboFluid_.Create("UBO_FluidSim");
    uboFluid_.Storage(sizeof(rhi::FluidSimUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);

    uboBrush_.Create("UBO_BreathBrush");
    uboBrush_.Storage(sizeof(rhi::BrushUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);

    // Pure GPU-resident SSBOs (cleared via glClearNamedBuffer* -> zero VIDEO<->HOST migration warnings!)
    ssboMetrics_.Create("SSBO_SimMetrics");
    ssboMetrics_.Storage(sizeof(rhi::SimMetricsGPU), nullptr, 0);

    ssboParticles_.Create("SSBO_GpuParticles_32k");
    ssboParticles_.Storage(static_cast<GLsizeiptr>(rhi::kMaxParticles * sizeof(rhi::ParticleGPU)), nullptr, 0);
    const uint32_t zeroU = 0u;
    glClearNamedBufferData(ssboParticles_.Id(), GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroU);

    const uint32_t metaInit[4] = {0u, 0u, 0u, 0u};
    ssboParticleMeta_.Create("SSBO_GpuParticleMeta");
    ssboParticleMeta_.Storage(sizeof(metaInit), metaInit, 0);

    const rhi::SimProbesGPU zeroProbes{};
    ssboProbes_.Create("SSBO_GameplayProbes");
    ssboProbes_.Storage(sizeof(rhi::SimProbesGPU), &zeroProbes, 0);

    minimapTex_.Create(GL_TEXTURE_2D, "Tex_Live_Minimap_128");
    minimapTex_.Storage2D(1, GL_RGBA8, 128, 128);
    minimapTex_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    minimapTex_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    minimapTex_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    minimapTex_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    const GLbitfield mapFlags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    for (int i = 0; i < 2; ++i) {
        readbackBuf_[i].Create("Buf_SimMetricsReadback_" + std::to_string(i));
        readbackBuf_[i].Storage(sizeof(rhi::SimMetricsGPU), nullptr, mapFlags);
        readbackPtr_[i] = static_cast<const rhi::SimMetricsGPU*>(
            glMapNamedBufferRange(readbackBuf_[i].Id(), 0, sizeof(rhi::SimMetricsGPU), mapFlags));

        probeReadbackBuf_[i].Create("Buf_SimProbesReadback_" + std::to_string(i));
        probeReadbackBuf_[i].Storage(sizeof(rhi::SimProbesGPU), nullptr, mapFlags);
        probeReadbackPtr_[i] = static_cast<const rhi::SimProbesGPU*>(
            glMapNamedBufferRange(probeReadbackBuf_[i].Id(), 0, sizeof(rhi::SimProbesGPU), mapFlags));
        readbackFence_[i] = nullptr;
    }

    initialized_ = true;
    return true;
}

void FluidSim::Shutdown() {
    for (int i = 0; i < 2; ++i) {
        if (readbackFence_[i]) {
            glDeleteSync(readbackFence_[i]);
            readbackFence_[i] = nullptr;
        }
        if (readbackBuf_[i] && readbackPtr_[i]) {
            glUnmapNamedBuffer(readbackBuf_[i].Id());
            readbackPtr_[i] = nullptr;
        }
        if (probeReadbackBuf_[i] && probeReadbackPtr_[i]) {
            glUnmapNamedBuffer(probeReadbackBuf_[i].Id());
            probeReadbackPtr_[i] = nullptr;
        }
        readbackBuf_[i].Reset();
        probeReadbackBuf_[i].Reset();
        sandH_[i].Reset();
        waterH_[i].Reset();
        waterFlux_[i].Reset();
        lavaHT_[i].Reset();
        lavaFlux_[i].Reset();
        vegFireWet_[i].Reset();
    }
    bedrockH_.Reset();
    obsidian_.Reset();
    waterVel_.Reset();
    lavaVel_.Reset();
    minimapTex_.Reset();
    ssboProbes_.Reset();
    ssboParticleMeta_.Reset();
    ssboParticles_.Reset();
    ssboMetrics_.Reset();
    uboBrush_.Reset();
    uboFluid_.Reset();
    cachedBedrock_.clear();
    cachedSand_.clear();
    cachedCraterGlow_.clear();
    cachedVegInit_.clear();
    initialized_ = false;
}

void FluidSim::LoadIsland(const IslandHeightfield& hf, bool fillOcean) {
    if (!initialized_) return;

    gridRes_ = hf.params.gridResolution;
    worldSize_ = hf.params.worldSize;
    seaLevel_ = hf.params.seaLevel;
    springXZ_ = glm::vec2(hf.stats.springSpot.x, hf.stats.springSpot.z);
    breachXZ_ = glm::vec2(hf.stats.breachSpot.x, hf.stats.breachSpot.z);
    calderaXZ_ = glm::vec2(hf.stats.calderaCenter.x, hf.stats.calderaCenter.z);
    calderaB_XZ_ = glm::vec2(hf.stats.calderaCenterB.x, hf.stats.calderaCenterB.z);
    breachB_XZ_ = glm::vec2(hf.stats.breachSpotB.x, hf.stats.breachSpotB.z);
    hearthXZ_ = glm::vec2(hf.stats.villageSpot.x, hf.stats.villageSpot.z);
    calderaRadius_ = hf.stats.calderaRadius;
    calderaRadiusB_ = hf.stats.calderaRadiusB;
    hasSecondVolcano_ = hf.stats.hasSecondVolcano;
    hasSpringShrine_ = hf.stats.hasSpringShrine;
    for (size_t i = 0; i < 4; ++i) {
        if (i < hf.stats.villages.size()) {
            villageCenters_[i] = glm::vec4(hf.stats.villages[i].center.x, hf.stats.villages[i].center.z, 1.0f, 0.0f);
        } else {
            villageCenters_[i] = glm::vec4(0.0f);
        }
    }

    cachedBedrock_ = hf.bedrock;
    cachedSand_ = hf.sand;
    cachedCraterGlow_ = hf.craterGlow;
    cachedVegInit_ = hf.vegInit;

    auto initTex2D = [&](rhi::Texture& tex, std::string_view label, GLenum internalFmt, GLint filter) {
        tex.Create(GL_TEXTURE_2D, label);
        tex.Storage2D(1, internalFmt, gridRes_, gridRes_);
        tex.Parameteri(GL_TEXTURE_MIN_FILTER, filter);
        tex.Parameteri(GL_TEXTURE_MAG_FILTER, filter);
        tex.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        tex.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };

    initTex2D(bedrockH_,       "Tex_Sim_BedrockH",      GL_R32F,    GL_LINEAR);
    initTex2D(sandH_[0],       "Tex_Sim_SandH_0",       GL_R32F,    GL_LINEAR);
    initTex2D(sandH_[1],       "Tex_Sim_SandH_1",       GL_R32F,    GL_LINEAR);
    initTex2D(obsidian_,       "Tex_Sim_ObsidianHeat",  GL_RG16F,   GL_LINEAR);
    initTex2D(waterH_[0],      "Tex_Sim_WaterH_0",      GL_R32F,    GL_LINEAR);
    initTex2D(waterH_[1],      "Tex_Sim_WaterH_1",      GL_R32F,    GL_LINEAR);
    initTex2D(waterFlux_[0],   "Tex_Sim_WaterFlux_0",   GL_RGBA32F, GL_NEAREST);
    initTex2D(waterFlux_[1],   "Tex_Sim_WaterFlux_1",   GL_RGBA32F, GL_NEAREST);
    initTex2D(waterVel_,       "Tex_Sim_WaterVel",      GL_RG16F,   GL_LINEAR);
    initTex2D(lavaHT_[0],      "Tex_Sim_LavaHT_0",      GL_RG32F,   GL_LINEAR);
    initTex2D(lavaHT_[1],      "Tex_Sim_LavaHT_1",      GL_RG32F,   GL_LINEAR);
    initTex2D(lavaFlux_[0],    "Tex_Sim_LavaFlux_0",    GL_RGBA32F, GL_NEAREST);
    initTex2D(lavaFlux_[1],    "Tex_Sim_LavaFlux_1",    GL_RGBA32F, GL_NEAREST);
    initTex2D(lavaVel_,        "Tex_Sim_LavaVel",       GL_RG16F,   GL_LINEAR);
    initTex2D(vegFireWet_[0],  "Tex_Sim_VegFireWet_0",  GL_RGBA16F, GL_LINEAR);
    initTex2D(vegFireWet_[1],  "Tex_Sim_VegFireWet_1",  GL_RGBA16F, GL_LINEAR);

    glTextureSubImage2D(bedrockH_.Id(), 0, 0, 0, gridRes_, gridRes_, GL_RED, GL_FLOAT, cachedBedrock_.data());
    for (int i = 0; i < 2; ++i) {
        glTextureSubImage2D(sandH_[i].Id(), 0, 0, 0, gridRes_, gridRes_, GL_RED, GL_FLOAT, cachedSand_.data());
    }

    const size_t count = static_cast<size_t>(gridRes_) * static_cast<size_t>(gridRes_);
    std::vector<glm::vec2> initObs(count, glm::vec2(0.0f));
    for (size_t i = 0; i < count; ++i) {
        float g = (i < cachedCraterGlow_.size()) ? cachedCraterGlow_[i] : 0.0f;
        if (g > 0.01f) {
            initObs[i] = glm::vec2(g, g * 0.92f);
        }
    }
    glTextureSubImage2D(obsidian_.Id(), 0, 0, 0, gridRes_, gridRes_, GL_RG, GL_FLOAT, initObs.data());

    std::vector<glm::vec4> initVeg(count, glm::vec4(0.0f));
    for (size_t i = 0; i < count; ++i) {
        float h = cachedBedrock_[i] + cachedSand_[i];
        float v = (i < cachedVegInit_.size()) ? cachedVegInit_[i] : 0.0f;
        float wet = std::clamp(1.0f - (h - seaLevel_) / 1.4f, 0.0f, 1.0f);
        initVeg[i] = glm::vec4(v, 0.0f, wet, 0.0f);
    }
    for (int i = 0; i < 2; ++i) {
        glTextureSubImage2D(vegFireWet_[i].Id(), 0, 0, 0, gridRes_, gridRes_, GL_RGBA, GL_FLOAT, initVeg.data());
    }

    sandIdx_ = 0;
    lavaIdx_ = 0;
    vegIdx_ = 0;

    RenderConfig defaultCfg{};
    UploadFluidUbo(defaultCfg, false, false);
    ResetWater(fillOcean);
}

void FluidSim::ResetWater(bool fillOcean) {
    if (!initialized_ || cachedBedrock_.empty()) return;

    const size_t count = static_cast<size_t>(gridRes_) * static_cast<size_t>(gridRes_);
    std::vector<float> initWater(count, 0.0f);
    double exactInitVol = 0.0;
    const float cellSize = worldSize_ / static_cast<float>(gridRes_ - 1);
    const double cellArea = static_cast<double>(cellSize) * static_cast<double>(cellSize);

    if (fillOcean) {
        const float halfSize = worldSize_ * 0.5f;
        for (int iz = 0; iz < gridRes_; ++iz) {
            float wz = -halfSize + static_cast<float>(iz) * cellSize;
            for (int ix = 0; ix < gridRes_; ++ix) {
                float wx = -halfSize + static_cast<float>(ix) * cellSize;
                size_t i = static_cast<size_t>(iz) * static_cast<size_t>(gridRes_) + static_cast<size_t>(ix);
                float totalH = cachedBedrock_[i] + cachedSand_[i];
                float w = std::max(0.0f, seaLevel_ - totalH);
                if (hasSpringShrine_) {
                    float dSp = glm::length(glm::vec2(wx, wz) - springXZ_);
                    if (dSp < 14.0f) {
                        w = std::max(w, 1.8f * (1.0f - dSp / 14.0f) + 0.45f);
                    }
                }
                initWater[i] = w;
                exactInitVol += static_cast<double>(w) * cellArea;
            }
        }
    }

    const float zero4[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float zero2[2] = {0.0f, 0.0f};
    for (int i = 0; i < 2; ++i) {
        glTextureSubImage2D(waterH_[i].Id(), 0, 0, 0, gridRes_, gridRes_, GL_RED, GL_FLOAT, initWater.data());
        glClearTexImage(waterFlux_[i].Id(), 0, GL_RGBA, GL_FLOAT, zero4);
        glClearTexImage(lavaHT_[i].Id(), 0, GL_RG, GL_FLOAT, zero2);
        glClearTexImage(lavaFlux_[i].Id(), 0, GL_RGBA, GL_FLOAT, zero4);
    }
    glClearTexImage(waterVel_.Id(), 0, GL_RG, GL_FLOAT, zero2);
    glClearTexImage(lavaVel_.Id(), 0, GL_RG, GL_FLOAT, zero2);

    const uint32_t zeroU = 0u;
    glClearNamedBufferData(ssboParticles_.Id(), GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroU);
    glClearNamedBufferData(ssboParticleMeta_.Id(), GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroU);
    if (ssboProbes_) {
        glClearNamedBufferData(ssboProbes_.Id(), GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroU);
    }

    // Cancel any in-flight async GPU readback fences so stale hazards/walkability from the previous island NEVER leak!
    for (int i = 0; i < 2; ++i) {
        if (readbackFence_[i]) {
            glDeleteSync(readbackFence_[i]);
            readbackFence_[i] = nullptr;
        }
    }
    latestProbes_ = rhi::SimProbesGPU{};
    pendingPowers_.clear();
    pendingBrush_ = rhi::BrushUBO{};

    waterIdx_ = 0;
    lavaIdx_ = 0;
    simTicks_ = 0;
    waterAnimTime_ = 0.0f;
    hasPendingDrop_ = false;
    hasPendingLavaDrop_ = false;
    tsunamiPhase_ = 0;
    tsunamiPhaseTick_ = 0;
    tsunamiProgress_ = 0.0f;

    metrics_ = FluidMetrics{};
    metrics_.initialVolumeM3 = exactInitVol;
    metrics_.totalVolumeM3 = exactInitVol;
    baselineCaptured_ = fillOcean;
    hasValidReadback_ = false;
}

void FluidSim::QueueWaterDrop(float worldX, float worldZ, float radius, float addedHeight) {
    hasPendingDrop_ = true;
    pendingDrop_ = glm::vec4(worldX, worldZ, std::max(radius, 1.5f), addedHeight);
}

void FluidSim::QueueLavaDrop(float worldX, float worldZ, float radius, float addedHeight) {
    hasPendingLavaDrop_ = true;
    pendingLavaDrop_ = glm::vec4(worldX, worldZ, std::max(radius, 1.5f), addedHeight);
}

void FluidSim::QueueTotemPower(int powerId, float worldX, float worldZ, float radius) {
    if (powerId == 6) {
        // [4] Cryo-Lock cancels any active tsunami generator cleanly so warnings/roar/resurge stop!
        tsunamiPhase_ = 0;
        tsunamiPhaseTick_ = 0;
        tsunamiProgress_ = 0.0f;
    }
    pendingPowers_.push_back(glm::vec4(worldX, worldZ, std::max(radius, 6.0f), static_cast<float>(powerId)));
}

void FluidSim::TriggerTsunami(int edge, float waveHeight, int surgeTicks) {
    tsunamiEdge_ = std::clamp(edge, 0, 3);
    tsunamiHeight_ = std::clamp(waveHeight, 4.0f, 26.0f);
    tsunamiDrawbackTicks_ = 160;
    tsunamiSurgeTicks_ = std::max(surgeTicks, 240);
    tsunamiPhase_ = 1;
    tsunamiPhaseTick_ = 0;
    tsunamiProgress_ = 0.0f;
    Logger::Instance().Info("Triggered 3-stage Soliton Tsunami (edge=" + std::to_string(tsunamiEdge_) +
                            ", height=" + std::to_string(tsunamiHeight_) + "m)");
}

void FluidSim::UploadFluidUbo(const RenderConfig& config, bool includeWaterDrop, bool includeLavaDrop) {
    const float cellSize = worldSize_ / static_cast<float>(gridRes_ - 1);
    const float subDt = static_cast<float>(TimeStep::kFixedDt) / static_cast<float>(kSubstepsPerTick);

    rhi::FluidSimUBO ubo{};
    ubo.gridParams = glm::vec4(static_cast<float>(gridRes_), worldSize_, cellSize, seaLevel_);
    ubo.physParams = glm::vec4(subDt, 9.81f, std::clamp(config.pipeArea * 1.45f, 0.2f, 6.5f), 0.9985f);
    ubo.springParams = glm::vec4(
        springXZ_.x, springXZ_.y, 8.5f,
        (hasSpringShrine_ && config.springEnabled && !config.closedBasinMode) ? config.springRate : 0.0f);
    ubo.dropParams = includeWaterDrop ? pendingDrop_ : glm::vec4(0.0f);
    ubo.tsunamiParams = glm::vec4(
        static_cast<float>(tsunamiEdge_),
        tsunamiHeight_,
        config.closedBasinMode ? 0.0f : static_cast<float>(tsunamiPhase_),
        config.closedBasinMode ? 1.0f : 0.0f);
    ubo.tsunamiWave = glm::vec4(
        tsunamiProgress_,
        std::clamp(config.stillWaterTimer / 1.5f, 0.0f, 1.0f),
        config.rainRate,
        static_cast<float>(simTicks_) * static_cast<float>(TimeStep::kFixedDt));
    ubo.volcanoParams = glm::vec4(
        calderaXZ_.x, calderaXZ_.y, std::max(calderaRadius_ * 0.72f, 7.0f),
        config.closedBasinMode ? 0.0f : config.eruptionRate);
    ubo.lavaPhys = glm::vec4(1.45f, 1200.0f, 16.0f, 0.80f);
    ubo.lavaDropParams = includeLavaDrop ? pendingLavaDrop_ : glm::vec4(0.0f);
    ubo.emitterPosXZ = glm::vec4(breachXZ_.x, breachXZ_.y, hearthXZ_.x, hearthXZ_.y);
    ubo.volcanoParamsB = glm::vec4(
        calderaB_XZ_.x, calderaB_XZ_.y,
        hasSecondVolcano_ ? std::max(calderaRadiusB_ * 0.72f, 7.0f) : 0.0f,
        (hasSecondVolcano_ && !config.closedBasinMode) ? config.eruptionRate : 0.0f);
    ubo.breachPosB = glm::vec4(breachB_XZ_.x, breachB_XZ_.y, waterAnimTime_, 0.0f);
    for (size_t i = 0; i < 4; ++i) {
        ubo.villageCenters[i] = villageCenters_[i];
    }

    uboFluid_.SubData(0, sizeof(ubo), &ubo);
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboFluidSim, uboFluid_.Id());
}

void FluidSim::StepTick(const RenderConfig& config, rhi::ShaderManager& shaders) {
    if (!initialized_ || !bedrockH_) return;

    const GLuint groups = static_cast<GLuint>((gridRes_ + 15) / 16);

    const GLuint progWaterSrc  = shaders.Get("water_source");
    const GLuint progWaterFlux = shaders.Get("water_flux");
    const GLuint progWaterH    = shaders.Get("water_height_vel");
    const GLuint progLavaSrc   = shaders.Get("lava_source");
    const GLuint progLavaFlux  = shaders.Get("lava_flux");
    const GLuint progLavaH     = shaders.Get("lava_height_vel");
    const GLuint progReact     = shaders.Get("lava_water_react");
    const GLuint progParticles = shaders.Get("particles_sim");
    if (progWaterSrc == 0 || progWaterFlux == 0 || progWaterH == 0) return;

    // Monotonic water animation clock slows gracefully during Cryo-Lock without ever snapping or strobing on thaw!
    const float jellFrac = std::clamp(config.stillWaterTimer / 1.5f, 0.0f, 1.0f);
    waterAnimTime_ += static_cast<float>(TimeStep::kFixedDt) * (1.0f - jellFrac * 0.94f);

    if (config.stillWaterTimer > 0.15f) {
        // Cryo-Lock actively neutralizes any scheduled/incoming tsunami instead of delaying it until thaw!
        if (tsunamiPhase_ != 0) {
            tsunamiPhase_ = 0;
            tsunamiPhaseTick_ = 0;
            tsunamiProgress_ = 0.0f;
        }
    } else {
        if (tsunamiPhase_ == 1) {
            tsunamiProgress_ = static_cast<float>(tsunamiPhaseTick_) / static_cast<float>(std::max(tsunamiDrawbackTicks_, 1));
            if (++tsunamiPhaseTick_ >= tsunamiDrawbackTicks_) {
                tsunamiPhase_ = 2;
                tsunamiPhaseTick_ = 0;
                tsunamiProgress_ = 0.0f;
            }
        } else if (tsunamiPhase_ == 2) {
            tsunamiProgress_ = static_cast<float>(tsunamiPhaseTick_) / static_cast<float>(std::max(tsunamiSurgeTicks_, 1));
            if (++tsunamiPhaseTick_ >= tsunamiSurgeTicks_) {
                tsunamiPhase_ = 0;
                tsunamiPhaseTick_ = 0;
                tsunamiProgress_ = 0.0f;
            }
        }
    }

    // Deterministic ballistic volcanic lava bomb impacts during active eruption (alternates calderas on TwinCalderas!)
    if (config.eruptionRate > 1.0f && !config.closedBasinMode && !hasPendingLavaDrop_ && (simTicks_ % 210ULL) == 95ULL) {
        uint64_t k = (simTicks_ / 210ULL);
        float ang = static_cast<float>(k) * 2.39996f;
        const bool useB = hasSecondVolcano_ && ((k & 1ULL) == 1ULL);
        const glm::vec2 activeCal = useB ? calderaB_XZ_ : calderaXZ_;
        const float activeRad = useB ? calderaRadiusB_ : calderaRadius_;
        glm::vec2 dirToValley = glm::length(hearthXZ_ - activeCal) > 1.0f
            ? glm::normalize(hearthXZ_ - activeCal)
            : glm::vec2(0.5f, 0.8f);
        glm::vec2 flankCenter = activeCal + dirToValley * (activeRad * 1.85f);
        float spread = 16.0f + static_cast<float>(k % 3ULL) * 7.0f;
        QueueLavaDrop(flankCenter.x + std::cos(ang) * spread, flankCenter.y + std::sin(ang) * spread, 6.5f, 1.4f);
    }

    const bool hadWaterDrop = hasPendingDrop_;
    const bool hadLavaDrop  = hasPendingLavaDrop_;
    UploadFluidUbo(config, hadWaterDrop, hadLavaDrop);
    hasPendingDrop_ = false;
    hasPendingLavaDrop_ = false;

    // 0. Breath of the World GPU Sculpting Brush + Live Cursor Surface Probe
    if (GLuint progBrush = shaders.Get("breath_brush")) {
        uboBrush_.SubData(0, sizeof(pendingBrush_), &pendingBrush_);
        glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboBrush, uboBrush_.Id());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticles, ssboParticles_.Id());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticleMeta, ssboParticleMeta_.Id());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboProbes, ssboProbes_.Id());

        glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
        glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
        glBindImageTexture(rhi::kImgSlot2, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
        glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RG32F);
        glBindImageTexture(rhi::kImgSlot4, vegFireWet_[vegIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
        glBindImageTexture(rhi::kImgSlot5, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
        glUseProgram(progBrush);
        glDispatchCompute(groups, groups, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
    }

    // 0b. One-shot Elemental Totem Powers & Wildfire Ignition
    if (!pendingPowers_.empty()) {
        if (GLuint progPower = shaders.Get("totem_power")) {
            glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboBrush, uboBrush_.Id());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticles, ssboParticles_.Id());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticleMeta, ssboParticleMeta_.Id());
            glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
            glBindImageTexture(rhi::kImgSlot1, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
            glBindImageTexture(rhi::kImgSlot2, waterFlux_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);
            glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RG32F);
            glBindImageTexture(rhi::kImgSlot4, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RG16F);
            glBindImageTexture(rhi::kImgSlot5, vegFireWet_[vegIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
            glBindImageTexture(rhi::kImgSlot6, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
            glUseProgram(progPower);
            for (const auto& pw : pendingPowers_) {
                rhi::BrushUBO pUbo{};
                pUbo.cursorPosRad = pw;
                uboBrush_.SubData(0, sizeof(pUbo), &pUbo);
                glDispatchCompute(groups, groups, 1);
                glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
            }
            // Restore active BrushUBO for downstream render passes (cursor ring)
            uboBrush_.SubData(0, sizeof(pendingBrush_), &pendingBrush_);
        }
        pendingPowers_.clear();
    }

    // 1. Water sources, drops, 3-stage Soliton Tsunami & 4 virtual-pipe substeps
    glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
    glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
    glBindImageTexture(rhi::kImgSlot2, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
    glBindImageTexture(rhi::kImgSlot3, waterFlux_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);
    glUseProgram(progWaterSrc);
    glDispatchCompute(groups, groups, 1);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

    for (int s = 0; s < kSubstepsPerTick; ++s) {
        const int src = waterIdx_;
        const int dst = 1 - waterIdx_;

        glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot2, waterH_[src].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot3, waterFlux_[src].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
        glBindImageTexture(rhi::kImgSlot4, waterFlux_[dst].Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
        glUseProgram(progWaterFlux);
        glDispatchCompute(groups, groups, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        glBindImageTexture(rhi::kImgSlot0, waterH_[src].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot1, waterH_[dst].Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot2, waterFlux_[dst].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
        glBindImageTexture(rhi::kImgSlot3, waterVel_.Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        glUseProgram(progWaterH);
        glDispatchCompute(groups, groups, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        waterIdx_ = dst;
    }

    // 2. Viscous Molten Lava eruption + 2 temperature-dependent viscous virtual-pipe substeps
    if (config.enableLava && !config.closedBasinMode && progLavaSrc != 0 && progLavaFlux != 0 && progLavaH != 0) {
        glBindImageTexture(rhi::kImgSlot0, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RG32F);
        glUseProgram(progLavaSrc);
        glDispatchCompute(groups, groups, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        for (int s = 0; s < 2; ++s) {
            const int src = lavaIdx_;
            const int dst = 1 - lavaIdx_;

            glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot2, lavaHT_[src].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32F);
            glBindImageTexture(rhi::kImgSlot3, lavaFlux_[src].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
            glBindImageTexture(rhi::kImgSlot4, lavaFlux_[dst].Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
            glUseProgram(progLavaFlux);
            glDispatchCompute(groups, groups, 1);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

            glBindImageTexture(rhi::kImgSlot0, lavaHT_[src].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32F);
            glBindImageTexture(rhi::kImgSlot1, lavaHT_[dst].Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG32F);
            glBindImageTexture(rhi::kImgSlot2, lavaFlux_[dst].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
            glBindImageTexture(rhi::kImgSlot3, lavaVel_.Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
            glBindImageTexture(rhi::kImgSlot4, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
            glBindImageTexture(rhi::kImgSlot5, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RG16F);
            glUseProgram(progLavaH);
            glDispatchCompute(groups, groups, 1);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

            lavaIdx_ = dst;
        }
    }

    // 3. Lava + Water -> Solid Obsidian + Steam/Ember/Spray Particle Emission
    if (!config.closedBasinMode && progReact != 0) {
        const uint32_t zeroReact = 0u;
        glClearNamedBufferSubData(ssboParticleMeta_.Id(), GL_R32UI, 8, sizeof(zeroReact), GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroReact);

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticles, ssboParticles_.Id());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticleMeta, ssboParticleMeta_.Id());

        glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
        glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot2, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
        glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RG32F);
        glBindImageTexture(rhi::kImgSlot4, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RG16F);
        glBindImageTexture(rhi::kImgSlot5, waterVel_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
        glBindImageTexture(rhi::kImgSlot6, vegFireWet_[vegIdx_].Id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
        glUseProgram(progReact);
        glDispatchCompute(groups, groups, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
    }

    // 3b. Every 2 ticks: Symmetric Sand Talus Erosion + Moisture Vegetation & Cellular Wildfire
    if (!config.closedBasinMode && (simTicks_ & 1u) == 0u) {
        if (GLuint progSand = shaders.Get("sand_erosion")) {
            const int sSrc = sandIdx_;
            const int sDst = 1 - sandIdx_;
            glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot1, sandH_[sSrc].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot2, sandH_[sDst].Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot3, waterVel_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
            glUseProgram(progSand);
            glDispatchCompute(groups, groups, 1);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            sandIdx_ = sDst;
        }
        if (GLuint progVeg = shaders.Get("veg_fire")) {
            const int vSrc = vegIdx_;
            const int vDst = 1 - vegIdx_;
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticles, ssboParticles_.Id());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticleMeta, ssboParticleMeta_.Id());
            glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot2, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32F);
            glBindImageTexture(rhi::kImgSlot4, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
            glBindImageTexture(rhi::kImgSlot5, vegFireWet_[vSrc].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
            glBindImageTexture(rhi::kImgSlot6, vegFireWet_[vDst].Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
            glUseProgram(progVeg);
            glDispatchCompute(groups, groups, 1);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
            vegIdx_ = vDst;
        }
    }

    // 3c. 64x64 Gameplay Walkability Bitmask, Village Hazard Probes & Cozy Hearth Smoke (< 0.015 ms)
    if (GLuint progProbes = shaders.Get("gameplay_probes")) {
        // Zero walkMaskBits on GPU before atomicOr (ensure preceding SSBO writes finish before clear!)
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
        const uint32_t zeroBit = 0u;
        glClearNamedBufferSubData(
            ssboProbes_.Id(), GL_R32UI,
            static_cast<GLintptr>(offsetof(rhi::SimProbesGPU, walkMaskBits)),
            sizeof(rhi::SimProbesGPU::walkMaskBits),
            GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroBit);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboProbes, ssboProbes_.Id());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticles, ssboParticles_.Id());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticleMeta, ssboParticleMeta_.Id());
        glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot2, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32F);
        glBindImageTexture(rhi::kImgSlot4, vegFireWet_[vegIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
        glUseProgram(progProbes);
        glDispatchCompute(4, 4, 1); // 64x64 / 16x16 = 4x4 groups
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }

    // 4. Advance all 32,768 GPU Particles (buoyant steam curl, ember arcs, tsunami spray)
    if (config.enableParticles && progParticles != 0) {
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticles, ssboParticles_.Id());
        glUseProgram(progParticles);
        glDispatchCompute((rhi::kMaxParticles + 127u) / 128u, 1, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }

    // 4b. Update 128x128 Live GPU Radar Minimap every 2 ticks (< 0.02 ms)
    if ((simTicks_ & 1u) == 0u && minimapTex_) {
        if (GLuint progMini = shaders.Get("minimap")) {
            glBindImageTexture(rhi::kImgSlot0, bedrockH_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot1, sandH_[sandIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot2, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32F);
            glBindImageTexture(rhi::kImgSlot4, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
            glBindImageTexture(rhi::kImgSlot5, vegFireWet_[vegIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
            glBindImageTexture(rhi::kImgSlot6, minimapTex_.Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
            glUseProgram(progMini);
            glDispatchCompute(8, 8, 1); // 128x128 / 16x16 = 8x8 groups
        }
    }

    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
    ++simTicks_;
    metrics_.simTicks = simTicks_;

    if (hadWaterDrop && config.closedBasinMode && !baselineCaptured_) {
        CaptureBaselineVolume(shaders);
    }
}

void FluidSim::CaptureBaselineVolume(rhi::ShaderManager& shaders) {
    FluidMetrics snap = FlushFinalMetrics(shaders);
    metrics_.initialVolumeM3 = snap.totalVolumeM3;
    metrics_.volumeDriftPct = 0.0;
    baselineCaptured_ = true;
}

void FluidSim::DispatchAsyncMetrics(rhi::ShaderManager& shaders) {
    if (!initialized_ || !bedrockH_) return;
    const GLuint prog = shaders.Get("sim_metrics");
    if (prog == 0) return;

    const int slot = readbackWriteIdx_;
    if (readbackFence_[slot]) {
        GLenum status = glClientWaitSync(readbackFence_[slot], 0, 0);
        if (status == GL_TIMEOUT_EXPIRED) {
            return;
        }
        glDeleteSync(readbackFence_[slot]);
        readbackFence_[slot] = nullptr;
    }

    const uint32_t zeroMetric = 0u;
    glClearNamedBufferData(ssboMetrics_.Id(), GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroMetric);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboSimMetrics, ssboMetrics_.Id());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticleMeta, ssboParticleMeta_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboFluidSim, uboFluid_.Id());

    glBindImageTexture(rhi::kImgSlot0, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
    glBindImageTexture(rhi::kImgSlot1, waterFlux_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
    glBindImageTexture(rhi::kImgSlot2, waterVel_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
    glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32F);
    glBindImageTexture(rhi::kImgSlot4, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
    glBindImageTexture(rhi::kImgSlot5, vegFireWet_[vegIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);

    const GLuint groups = static_cast<GLuint>((gridRes_ + 15) / 16);
    glUseProgram(prog);
    glDispatchCompute(groups, groups, 1);
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);

    glCopyNamedBufferSubData(ssboMetrics_.Id(), readbackBuf_[slot].Id(), 0, 0, sizeof(rhi::SimMetricsGPU));
    glCopyNamedBufferSubData(ssboProbes_.Id(), probeReadbackBuf_[slot].Id(), 0, 0, sizeof(rhi::SimProbesGPU));
    glMemoryBarrier(GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT);
    readbackFence_[slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    readbackWriteIdx_ = 1 - readbackWriteIdx_;
}

void FluidSim::PollAsyncMetrics() {
    if (!initialized_) return;
    for (int offset = 0; offset < 2; ++offset) {
        int slot = (readbackWriteIdx_ + offset) % 2;
        if (readbackFence_[slot] && readbackPtr_[slot]) {
            GLenum status = glClientWaitSync(readbackFence_[slot], 0, 0);
            if (status == GL_ALREADY_SIGNALED || status == GL_CONDITION_SATISFIED) {
                DecodeMetrics(*readbackPtr_[slot]);
                hasValidReadback_ = true;
                if (probeReadbackPtr_[slot]) {
                    latestProbes_ = *probeReadbackPtr_[slot];
                }
                glDeleteSync(readbackFence_[slot]);
                readbackFence_[slot] = nullptr;
            }
        }
    }
}

FluidMetrics FluidSim::FlushFinalMetrics(rhi::ShaderManager& shaders) {
    if (!initialized_ || !bedrockH_) return metrics_;
    const GLuint prog = shaders.Get("sim_metrics");
    if (prog == 0) return metrics_;

    const uint32_t zeroMetric = 0u;
    glClearNamedBufferData(ssboMetrics_.Id(), GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroMetric);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboSimMetrics, ssboMetrics_.Id());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticleMeta, ssboParticleMeta_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboFluidSim, uboFluid_.Id());
    glBindImageTexture(rhi::kImgSlot0, waterH_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
    glBindImageTexture(rhi::kImgSlot1, waterFlux_[waterIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
    glBindImageTexture(rhi::kImgSlot2, waterVel_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
    glBindImageTexture(rhi::kImgSlot3, lavaHT_[lavaIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32F);
    glBindImageTexture(rhi::kImgSlot4, obsidian_.Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
    glBindImageTexture(rhi::kImgSlot5, vegFireWet_[vegIdx_].Id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);

    const GLuint groups = static_cast<GLuint>((gridRes_ + 15) / 16);
    glUseProgram(prog);
    glDispatchCompute(groups, groups, 1);
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);

    if (readbackBuf_[0] && readbackPtr_[0]) {
        if (readbackFence_[0]) {
            glDeleteSync(readbackFence_[0]);
            readbackFence_[0] = nullptr;
        }
        glCopyNamedBufferSubData(ssboMetrics_.Id(), readbackBuf_[0].Id(), 0, 0, sizeof(rhi::SimMetricsGPU));
        glMemoryBarrier(GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT);
        glFinish();
        DecodeMetrics(*readbackPtr_[0]);
    } else {
        rhi::SimMetricsGPU raw{};
        glGetNamedBufferSubData(ssboMetrics_.Id(), 0, sizeof(raw), &raw);
        DecodeMetrics(raw);
    }
    return metrics_;
}

void FluidSim::DecodeMetrics(const rhi::SimMetricsGPU& raw) {
    uint64_t volDeciLiters = (static_cast<uint64_t>(raw.volumeHi) << 32u) | static_cast<uint64_t>(raw.volumeLo);
    metrics_.totalVolumeM3 = static_cast<double>(volDeciLiters) * 0.0001;
    metrics_.lavaVolumeM3 = static_cast<double>(raw.lavaVolLiters) * 0.001;
    metrics_.wetCellCount = raw.wetCellCount;
    metrics_.nanCellCount = raw.nanCellCount;
    metrics_.obsidianCells = raw.obsidianCells;
    metrics_.fireCells = raw.fireCells;
    metrics_.vegCells = raw.vegCells;
    metrics_.reactEvents = raw.reactEvents;
    metrics_.maxDepthM = static_cast<float>(raw.maxDepthMm) * 0.001f;
    metrics_.maxSpeedMs = static_cast<float>(raw.maxSpeedMm) * 0.001f;
    metrics_.simTicks = simTicks_;
    metrics_.valid = true;

    if (metrics_.initialVolumeM3 > 1e-3) {
        metrics_.volumeDriftPct =
            std::abs(metrics_.totalVolumeM3 - metrics_.initialVolumeM3) / metrics_.initialVolumeM3 * 100.0;
    } else {
        metrics_.volumeDriftPct = 0.0;
    }
}

} // namespace primordia::sim
