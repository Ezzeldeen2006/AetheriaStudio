#pragma once

#include "core/Camera.hpp"
#include "core/Config.hpp"
#include "helioclast/HelioclastSim.hpp"
#include "render/Mesh.hpp"
#include "render/PostFxPasses.hpp"
#include "rhi/GLHandles.hpp"
#include "rhi/GpuProfiler.hpp"
#include "rhi/ShaderManager.hpp"

#include <glm/glm.hpp>
#include <vector>

namespace primordia::helioclast {

struct ActiveHelioParticle {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    glm::vec3 color{1.0f};
    float size = 1.0f;
    float age = 0.0f;
    float life = 0.8f;
    int kind = 0; // 0=spark, 1=shockwave ring
};

struct HelioRenderOverlay {
    bool showGhost = false;
    bool showNoBuildZones = false;
    ConstructKind ghostKind = ConstructKind::HeliostatMirror;
    glm::vec2 ghostPosXZ{0.0f};
    float ghostYaw = 0.0f;
    bool ghostValid = false;
    std::vector<BeamSegment> previewBeams;

    bool showAimHandle = false;
    glm::vec2 aimHandlePosXZ{0.0f};
};

// OpenGL 4.6 Reversed-Z HDR + Jimenez Bloom + AgX Renderer for HELIOCLAST: Prism Foundry.
// Features celestial starfield sky dome, multi-part procedural 3D constructs & enemies,
// real-time analytical RGB laser reflections across a polished obsidian temple deck,
// volumetric additive laser shafts, and raymarched plasma singularities.
class HelioclastRenderer {
public:
    bool Initialize(rhi::ShaderManager& shaders, int width, int height);
    void Shutdown();
    void Resize(int width, int height);

    void SpawnParticles(const std::vector<HelioParticleEvent>& events);
    void StepParticles(float dt);
    void ClearParticles() noexcept { particles_.clear(); }

    void RenderFrame(
        const HelioclastSim& sim,
        const Camera& camera,
        const RenderConfig& config,
        double simTime,
        rhi::ShaderManager& shaders,
        render::PostFxPasses& postFx,
        rhi::GpuProfiler* profiler = nullptr,
        const HelioRenderOverlay* overlay = nullptr);

    void BlitLdrToSwapchain(int swapWidth, int swapHeight) const noexcept;
    GLuint LdrTextureId() const noexcept { return ldrColor_.Id(); }
    int RenderWidth() const noexcept { return width_; }
    int RenderHeight() const noexcept { return height_; }

private:
    void AllocateTargets(int width, int height);
    void BuildProceduralMeshes();
    void DrawMesh(const render::ProceduralMesh& mesh, const glm::mat4& model,
                  const glm::vec3& albedo, float rough, const glm::vec3& emissive, float metal, uint32_t mode);
    const render::ProceduralMesh& ConstructHeadMesh(ConstructKind kind) const noexcept;

    int width_ = 1280;
    int height_ = 720;
    bool initialized_ = false;

    rhi::Framebuffer hdrFbo_;
    rhi::Texture hdrColor_;
    rhi::Texture depthTex_;
    rhi::Framebuffer ldrFbo_;
    rhi::Texture ldrColor_;

    rhi::Buffer uboCamera_;
    rhi::Buffer uboLighting_;
    rhi::Buffer uboObject_;
    rhi::Buffer uboPostFx_;
    rhi::Buffer ssboBeams_;

    rhi::VertexArray fullscreenVao_;
    rhi::VertexArray beamVao_;
    rhi::Buffer beamVbo_;
    rhi::VertexArray particleVao_;
    rhi::Buffer particleVbo_;

    // Arena & Environment Meshes
    render::ProceduralMesh deckMesh_;
    render::ProceduralMesh ringMesh_;
    render::ProceduralMesh boxMesh_;
    render::ProceduralMesh prismMesh_;
    render::ProceduralMesh sphereMesh_;
    render::ProceduralMesh pedestalMesh_;
    render::ProceduralMesh obeliskMesh_;
    render::ProceduralMesh obeliskLanternMesh_;
    render::ProceduralMesh portalArchMesh_;
    render::ProceduralMesh chevronMesh_;
    render::ProceduralMesh collarMesh_;
    render::ProceduralMesh groundHaloMesh_;
    render::ProceduralMesh roadNodeMesh_;
    render::ProceduralMesh roadBollardMesh_;

    // Multi-Part, Multi-Material Construct Meshes
    render::ProceduralMesh emitterTurretMesh_;
    render::ProceduralMesh mirrorHeadMesh_;
    render::ProceduralMesh mirrorGlassMesh_;
    render::ProceduralMesh prismHeadMesh_;
    render::ProceduralMesh prismCrystalMesh_;
    render::ProceduralMesh condenserHeadMesh_;
    render::ProceduralMesh condenserLensMesh_;
    render::ProceduralMesh collectorHeadMesh_;
    render::ProceduralMesh collectorWingsMesh_;
    render::ProceduralMesh ampHeadMesh_;
    render::ProceduralMesh ampBladesMesh_;

    // Multi-Part, Multi-Material Articulated Enemy Meshes
    render::ProceduralMesh shardMesh_;
    render::ProceduralMesh hulkMesh_;
    render::ProceduralMesh wraithMesh_;
    render::ProceduralMesh hydraMesh_;
    render::ProceduralMesh stalkerMesh_;
    render::ProceduralMesh sprinterMesh_;
    render::ProceduralMesh bossBodyMesh_;
    render::ProceduralMesh enemyCoreMesh_;
    render::ProceduralMesh enemyWingMesh_;

    std::vector<ActiveHelioParticle> particles_;
};

} // namespace primordia::helioclast
