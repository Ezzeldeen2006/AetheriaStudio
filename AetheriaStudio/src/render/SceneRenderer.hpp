#pragma once

#include "core/Camera.hpp"
#include "core/Config.hpp"
#include "game/BreathController.hpp"
#include "game/VillagerSystem.hpp"
#include "render/IBLBaker.hpp"
#include "render/Mesh.hpp"
#include "render/PostFxPasses.hpp"
#include "render/PropInstancer.hpp"
#include "render/VolumetricPass.hpp"
#include "rhi/Bindings.hpp"
#include "rhi/GLHandles.hpp"
#include "rhi/GpuProfiler.hpp"
#include "rhi/GpuTypes.hpp"
#include "rhi/RenderGraph.hpp"
#include "rhi/ShaderManager.hpp"
#include "sim/FluidSim.hpp"
#include "sim/IslandGenerator.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace primordia::render {

struct SceneEntity {
    uint32_t id = 0;
    std::string name;
    glm::mat4 transform{1.0f};
    glm::vec3 baseColor{1.0f};
    float roughness = 0.65f;
    glm::vec3 emissive{0.0f};
    float metallic = 0.0f;
    uint32_t materialMode = 0; // 0 = prop, 1 = GPU-displaced terrain
    bool castsShadow = true;
    bool editable = true;
    const ProceduralMesh* mesh = nullptr;
};

class SceneRenderer {
public:
    bool Initialize(rhi::ShaderManager& shaders, int width, int height);
    void Shutdown();

    void Resize(int width, int height);
    void RebuildIsland(
        uint64_t seed,
        bool fillOcean = true,
        sim::IslandArchetype archetype = sim::IslandArchetype::VolcanicCove);
    void LoadGeneratedIsland(sim::IslandHeightfield&& hf, bool fillOcean = true);

    void StepFluidTick(const RenderConfig& config, rhi::ShaderManager& shaders, rhi::GpuProfiler* profiler = nullptr);

    void UpdateAnimatedAgents(
        const std::vector<rhi::AnimAgentGPU>& agents,
        const game::AgentDrawRanges& ranges,
        const std::vector<game::TotemRuntimeState>& totems);

    void SetBreathVisual(
        bool visible,
        const game::BreathState& state,
        const glm::vec3& orbPos,
        float orbRadius,
        const std::array<glm::vec3, 16>& ribbon) noexcept {
        breathVisible_ = visible;
        breathState_ = state;
        breathOrbPos_ = orbPos;
        breathOrbRadius_ = orbRadius;
        breathRibbon_ = ribbon;
    }

    void RenderFrame(
        const Camera& camera,
        const RenderConfig& config,
        double simTime,
        rhi::ShaderManager& shaders,
        rhi::GpuProfiler& profiler);

    uint32_t PickEntityAtViewportPixel(int px, int py) const noexcept;
    void BlitLdrToSwapchain(int swapWidth, int swapHeight) const noexcept;

    int RenderWidth() const noexcept { return width_; }
    int RenderHeight() const noexcept { return height_; }

    GLuint LdrTextureId() const noexcept { return ldrColor_.Id(); }
    GLuint HdrTextureId() const noexcept { return hdrColor_.Id(); }
    GLuint GAlbedoTextureId() const noexcept { return gAlbedoRough_.Id(); }
    GLuint GNormalTextureId() const noexcept { return gNormalMetal_.Id(); }
    GLuint GDepthTextureId() const noexcept { return gDepth_.Id(); }
    GLuint GEntityIdTextureId() const noexcept { return gEntityId_.Id(); }
    GLuint CsmArrayTextureId() const noexcept { return csmArray_.Id(); }
    GLuint GtaoTextureId() const noexcept { return postFx_.GtaoTextureId(); }

    sim::FluidSim& Fluid() noexcept { return fluidSim_; }
    const sim::FluidSim& Fluid() const noexcept { return fluidSim_; }
    const PropInstancer& Foliage() const noexcept { return propInstancer_; }
    PostFxPasses& PostFx() noexcept { return postFx_; }

    const sim::IslandHeightfield& Heightfield() const noexcept { return heightfield_; }
    std::vector<SceneEntity>& Entities() noexcept { return entities_; }
    const std::vector<SceneEntity>& Entities() const noexcept { return entities_; }
    SceneEntity* FindEntityById(uint32_t id) noexcept;

private:
    void AllocateRenderTargets(int width, int height);
    void AllocateCsmTarget(int resolution);
    void BuildRenderGraph(rhi::ShaderManager& shaders);
    void ComputeCsmMatrices(const Camera& camera, const RenderConfig& config, const glm::vec3& sunDir);
    void UploadCameraAndLighting(const Camera& camera, const RenderConfig& config, double simTime);

    int width_ = 1280;
    int height_ = 720;

    rhi::RenderBlackboard blackboard_;
    rhi::RenderGraph graph_;
    sim::FluidSim fluidSim_;
    IBLBaker iblBaker_;
    PostFxPasses postFx_;
    PropInstancer propInstancer_;
    VolumetricPass volumetric_;

    rhi::Buffer uboCamera_;
    rhi::Buffer uboLighting_;
    rhi::Buffer uboObject_;
    rhi::Buffer uboPostFx_;

    rhi::VertexArray fullscreenVao_;

    // G-Buffer (Reversed-Z)
    rhi::Framebuffer gbufferFbo_;
    rhi::Texture gAlbedoRough_;
    rhi::Texture gNormalMetal_;
    rhi::Texture gEmissiveFlags_;
    rhi::Texture gEntityId_;
    rhi::Texture gDepth_;

    // 4-Cascade Shadow Map Array (Forward-Z [0, 1])
    rhi::Framebuffer csmFbo_;
    rhi::Texture csmArray_;
    int csmResolution_ = rhi::kCsmResolution;
    uint32_t csmFrameCounter_ = 0u;
    bool csmForceAllCascades_ = true;
    glm::vec3 lastCsmSunDir_{0.0f};
    std::array<glm::mat4, rhi::kCsmCascadeCount> lightSpaceMatrices_{};
    std::array<glm::mat4, rhi::kCsmCascadeCount> renderedLightSpaceMatrices_{};
    std::array<bool, rhi::kCsmCascadeCount> csmRenderThisFrame_{true, true, true, true};
    glm::vec4 cascadeSplits_{32.0f, 95.0f, 240.0f, 700.0f};

    // HDR + Refracted Water/Forward FBO + Feedback-Free Scene & Depth Copies + LDR
    rhi::Framebuffer hdrFbo_;
    rhi::Framebuffer waterFbo_;
    rhi::Texture hdrColor_;
    rhi::Texture sceneColorCopy_;
    rhi::Texture depthCopy_;
    rhi::Framebuffer ldrFbo_;
    rhi::Texture ldrColor_;

    // Procedural meshes & scene state
    sim::IslandHeightfield heightfield_;
    ProceduralMesh terrainGridMesh_;     // 384x384 (High/Ultra)
    ProceduralMesh terrainGridMeshMed_;  // 256x256 (Medium)
    ProceduralMesh terrainGridMeshLow_;  // 192x192 (Low & CSM shadow geometry — 4x fewer shadow tris!)
    ProceduralMesh oceanSkirtMesh_;
    ProceduralMesh totemMesh_;
    ProceduralMesh totemCrystalMesh_;
    ProceduralMesh villagerMesh_;
    ProceduralMesh canoeMesh_;
    ProceduralMesh seabirdMesh_;
    ProceduralMesh lightBeamMesh_;
    ProceduralMesh plazaMesh_;
    ProceduralMesh hutMesh_;
    ProceduralMesh pierMesh_;
    ProceduralMesh breathOrbMesh_;
    std::array<ProceduralMesh, 4> coreChassisMeshes_;
    ProceduralMesh horizonRingMesh_;
    ProceduralMesh passagePortalMesh_;
    ProceduralMesh hydroPodMesh_;
    ProceduralMesh emberPodMesh_;
    ProceduralMesh vortexFunnelMesh_;
    ProceduralMesh spiritRibbonMesh_;
    std::vector<SceneEntity> entities_;

    rhi::Buffer ssboAnimAgents_;
    game::AgentDrawRanges agentRanges_{};
    struct AwakenedBeam {
        glm::vec3 pos{0.0f};
        glm::vec3 color{0.25f, 0.85f, 1.0f};
    };
    std::vector<AwakenedBeam> awakenedBeams_;
    struct RisingHutRef {
        size_t entityIdx = 0;
        size_t totemIdx = 0;
        glm::vec3 basePos{0.0f};
        float yawRad = 0.0f;
    };
    std::vector<RisingHutRef> risingHuts_;
    bool passageOpen_ = false;
    glm::vec3 passagePos_{0.0f};

    bool breathVisible_ = false;
    game::BreathState breathState_{};
    glm::vec3 breathOrbPos_{0.0f, 12.0f, 0.0f};
    float breathOrbRadius_ = 1.65f;
    std::array<glm::vec3, 16> breathRibbon_{};

    glm::vec3 currentSunDir_{0.5f, 0.5f, 0.5f};
    double lastSimTime_ = 0.0;
    const Camera* activeCamera_ = nullptr;
    const RenderConfig* activeConfig_ = nullptr;
    rhi::ShaderManager* activeShaders_ = nullptr;
};

} // namespace primordia::render
