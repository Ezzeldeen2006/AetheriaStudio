#include "render/SceneRenderer.hpp"

#include "core/Log.hpp"
#include "rhi/Bindings.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace primordia::render {

namespace {

glm::vec3 SunDirectionFromAngles(float azimuthDeg, float elevationDeg) noexcept {
    float az = glm::radians(azimuthDeg);
    float el = glm::radians(elevationDeg);
    return glm::normalize(glm::vec3(
        std::cos(el) * std::sin(az),
        std::sin(el),
        std::cos(el) * std::cos(az)));
}

} // namespace

bool SceneRenderer::Initialize(rhi::ShaderManager& shaders, int width, int height) {
    width_ = std::max(width, 64);
    height_ = std::max(height, 64);

    blackboard_.InitializeFallbacks();
    fullscreenVao_.Create("VAO_FullscreenTriangle");

    uboCamera_.Create("UBO_Camera");
    uboCamera_.Storage(sizeof(rhi::CameraUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);
    uboLighting_.Create("UBO_Lighting");
    uboLighting_.Storage(sizeof(rhi::LightingUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);
    uboObject_.Create("UBO_Object");
    uboObject_.Storage(sizeof(rhi::ObjectUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);
    uboPostFx_.Create("UBO_PostFx");
    uboPostFx_.Storage(sizeof(rhi::PostFxUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);

    bool ok = true;
    ok &= shaders.RegisterGraphics("csm_depth", "render/csm_depth.vert", "render/csm_depth.frag");
    ok &= shaders.RegisterGraphics("terrain_csm", "render/terrain_csm.vert", "render/csm_depth.frag");
    ok &= shaders.RegisterGraphics("agent_csm", "render/agent_csm.vert", "render/csm_depth.frag");
    ok &= shaders.RegisterGraphics("terrain_displaced", "render/terrain_displaced.vert", "render/gbuffer_mesh.frag");
    ok &= shaders.RegisterGraphics("gbuffer_mesh", "render/gbuffer_mesh.vert", "render/gbuffer_mesh.frag");
    ok &= shaders.RegisterGraphics("agent_anim", "render/agent_anim.vert", "render/gbuffer_mesh.frag");
    ok &= shaders.RegisterGraphics("totem_beam", "render/totem_beam.vert", "render/totem_beam.frag");
    ok &= shaders.RegisterGraphics("deferred_lighting", "render/fullscreen.vert", "render/deferred_lighting.frag");
    ok &= shaders.RegisterGraphics("lava_surface", "render/lava_surface.vert", "render/lava_surface.frag");
    ok &= shaders.RegisterGraphics("water_surface", "render/water_surface.vert", "render/water_surface.frag");
    ok &= shaders.RegisterGraphics("gpu_particles", "render/particles.vert", "render/particles.frag");
    ok &= shaders.RegisterGraphics("breath_cursor", "render/breath_cursor.vert", "render/breath_cursor.frag");
    ok &= shaders.RegisterGraphics("breath_orb", "render/breath_orb.vert", "render/breath_orb.frag");
    ok &= shaders.RegisterGraphics("spirit_vortex", "render/spirit_vortex.vert", "render/spirit_vortex.frag");
    ok &= shaders.RegisterGraphics("postprocess_agx", "render/fullscreen.vert", "render/postprocess_agx.frag");
    ok &= fluidSim_.Initialize(shaders);
    ok &= iblBaker_.Initialize(shaders);
    ok &= postFx_.Initialize(shaders, width_, height_);
    ok &= propInstancer_.Initialize(shaders);
    ok &= volumetric_.Initialize(shaders, width_, height_);
    if (!ok) {
        Logger::Instance().Error("One or more core/IBL/PostFx/fluid shaders failed to compile during SceneRenderer::Initialize");
        return false;
    }

    // 4-cascade CSM depth array (Forward-Z [0, 1] with hardware PCF compare)
    AllocateCsmTarget(rhi::kCsmResolution);
    if (!csmFbo_.IsComplete()) {
        Logger::Instance().Error("CSM framebuffer is incomplete");
        return false;
    }

    AllocateRenderTargets(width_, height_);

    // Build reusable high-craft meshes (LOD grids shared by terrain/water/lava + dedicated 192x192 shadow grid!)
    terrainGridMesh_    = ProceduralMesh::CreatePlane("GpuDisplacedGrid_384", 768.0f, 384, glm::vec3(1.0f));
    terrainGridMeshMed_ = ProceduralMesh::CreatePlane("GpuDisplacedGrid_256", 768.0f, 256, glm::vec3(1.0f));
    terrainGridMeshLow_ = ProceduralMesh::CreatePlane("GpuDisplacedGrid_192", 768.0f, 192, glm::vec3(1.0f));
    oceanSkirtMesh_    = ProceduralMesh::CreateOceanSkirt("OceanSkirt", 768.0f, 8400.0f);
    horizonRingMesh_   = ProceduralMesh::CreateHorizonRing("HorizonMountainRing", 1150.0f, 2800.0f);
    passagePortalMesh_ = ProceduralMesh::CreatePassagePortal("AncientPassagePortal");
    hydroPodMesh_      = ProceduralMesh::CreateNaturePod("HydroPodTree", 0u);
    emberPodMesh_      = ProceduralMesh::CreateNaturePod("EmberPodTree", 1u);
    vortexFunnelMesh_  = ProceduralMesh::CreateVortexFunnel("SpiritVortexFunnel");
    totemMesh_         = ProceduralMesh::CreateTotemAltarOnly("ElementalTotemAltar");
    totemCrystalMesh_  = ProceduralMesh::CreateTotemCrystal("TotemCrystal");
    villagerMesh_      = ProceduralMesh::CreateTribalVillager("TribalVillager");
    canoeMesh_         = ProceduralMesh::CreateOutriggerCanoe("OutriggerCanoe");
    seabirdMesh_       = ProceduralMesh::CreateSeabird("TropicalSeabird");
    lightBeamMesh_     = ProceduralMesh::CreateLightBeamCylinder("TotemLightBeam");
    plazaMesh_         = ProceduralMesh::CreateVillagePlaza("VillagePlaza");
    hutMesh_           = ProceduralMesh::CreateVillageHut("VillageHut");
    pierMesh_             = ProceduralMesh::CreateWoodenPier("WoodenPier");
    breathOrbMesh_        = ProceduralMesh::CreateSphere("BreathOrbSphere", 1.0f, 20, 28, glm::vec3(1.0f));
    coreChassisMeshes_[0] = ProceduralMesh::CreateSphere("GeoCore_PlasmaSphere", 1.0f, 20, 28, glm::vec3(1.0f));
    coreChassisMeshes_[1] = ProceduralMesh::CreateOctaCore("GeoCore_OctaDiamond");
    coreChassisMeshes_[2] = ProceduralMesh::CreateGyroRingCore("GeoCore_GyroRing");
    coreChassisMeshes_[3] = ProceduralMesh::CreateStarPrismCore("GeoCore_StarPrism");

    ssboAnimAgents_.Create("SSBO_AnimAgents");
    ssboAnimAgents_.Storage(static_cast<GLsizeiptr>(256 * sizeof(rhi::AnimAgentGPU)), nullptr, GL_DYNAMIC_STORAGE_BIT);

    RebuildIsland(42, true);
    BuildRenderGraph(shaders);

    return true;
}

void SceneRenderer::Shutdown() {
    volumetric_.Shutdown();
    propInstancer_.Shutdown();
    postFx_.Shutdown();
    iblBaker_.Shutdown();
    fluidSim_.Shutdown();
    entities_.clear();
    ssboAnimAgents_.Reset();
    awakenedBeams_.clear();
    terrainGridMesh_.Reset();
    terrainGridMeshMed_.Reset();
    terrainGridMeshLow_.Reset();
    oceanSkirtMesh_.Reset();
    totemMesh_.Reset();
    totemCrystalMesh_.Reset();
    villagerMesh_.Reset();
    canoeMesh_.Reset();
    seabirdMesh_.Reset();
    lightBeamMesh_.Reset();
    plazaMesh_.Reset();
    hutMesh_.Reset();
    pierMesh_.Reset();
    breathOrbMesh_.Reset();
    for (auto& cm : coreChassisMeshes_) cm.Reset();
    horizonRingMesh_.Reset();
    passagePortalMesh_.Reset();
    hydroPodMesh_.Reset();
    emberPodMesh_.Reset();
    vortexFunnelMesh_.Reset();
    spiritRibbonMesh_.Reset();

    ldrFbo_.Reset();
    ldrColor_.Reset();
    depthCopy_.Reset();
    sceneColorCopy_.Reset();
    waterFbo_.Reset();
    hdrFbo_.Reset();
    hdrColor_.Reset();
    csmFbo_.Reset();
    csmArray_.Reset();
    gbufferFbo_.Reset();
    gAlbedoRough_.Reset();
    gNormalMetal_.Reset();
    gEmissiveFlags_.Reset();
    gEntityId_.Reset();
    gDepth_.Reset();

    fullscreenVao_.Reset();
    uboPostFx_.Reset();
    uboObject_.Reset();
    uboLighting_.Reset();
    uboCamera_.Reset();
    blackboard_.Shutdown();
    graph_.Clear();
}

void SceneRenderer::AllocateCsmTarget(int resolution) {
    resolution = std::clamp(resolution, 512, rhi::kCsmResolution);
    if (csmArray_.Id() != 0u && csmResolution_ == resolution) return;
    csmResolution_ = resolution;

    csmArray_.Create(GL_TEXTURE_2D_ARRAY, "Tex_CSM_DepthArray");
    csmArray_.Storage3D(1, GL_DEPTH_COMPONENT32F, csmResolution_, csmResolution_, rhi::kCsmCascadeCount);
    csmArray_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    csmArray_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    csmArray_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    csmArray_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float borderColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    csmArray_.Parameterfv(GL_TEXTURE_BORDER_COLOR, borderColor);
    csmArray_.Parameteri(GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    csmArray_.Parameteri(GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    csmFbo_.Create("FBO_CSM");
    csmFbo_.AttachTextureLayer(GL_DEPTH_ATTACHMENT, csmArray_.Id(), 0, 0);
    glNamedFramebufferDrawBuffer(csmFbo_.Id(), GL_NONE);
    glNamedFramebufferReadBuffer(csmFbo_.Id(), GL_NONE);
    blackboard_.SetTexture("CSMArray", csmArray_.Id());
    csmForceAllCascades_ = true;
}

void SceneRenderer::AllocateRenderTargets(int width, int height) {
    width_ = std::max(width, 64);
    height_ = std::max(height, 64);

    gAlbedoRough_.Create(GL_TEXTURE_2D, "Tex_G_AlbedoRough");
    gAlbedoRough_.Storage2D(1, GL_RGBA8, width_, height_);
    gAlbedoRough_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gAlbedoRough_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    gNormalMetal_.Create(GL_TEXTURE_2D, "Tex_G_NormalMetal");
    gNormalMetal_.Storage2D(1, GL_RGBA16F, width_, height_);
    gNormalMetal_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gNormalMetal_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    gEmissiveFlags_.Create(GL_TEXTURE_2D, "Tex_G_EmissiveFlags");
    gEmissiveFlags_.Storage2D(1, GL_RGBA16F, width_, height_);
    gEmissiveFlags_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gEmissiveFlags_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    gEntityId_.Create(GL_TEXTURE_2D, "Tex_G_EntityID_R32UI");
    gEntityId_.Storage2D(1, GL_R32UI, width_, height_);
    gEntityId_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gEntityId_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    gDepth_.Create(GL_TEXTURE_2D, "Tex_G_Depth32F_ReversedZ");
    gDepth_.Storage2D(1, GL_DEPTH_COMPONENT32F, width_, height_);
    gDepth_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gDepth_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // Feedback-free copies for screen-space water refraction & soft particles
    depthCopy_.Create(GL_TEXTURE_2D, "Tex_DepthCopy_ReversedZ");
    depthCopy_.Storage2D(1, GL_DEPTH_COMPONENT32F, width_, height_);
    depthCopy_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    depthCopy_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    depthCopy_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    depthCopy_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    gbufferFbo_.Create("FBO_GBuffer");
    gbufferFbo_.AttachTexture(GL_COLOR_ATTACHMENT0, gAlbedoRough_.Id());
    gbufferFbo_.AttachTexture(GL_COLOR_ATTACHMENT1, gNormalMetal_.Id());
    gbufferFbo_.AttachTexture(GL_COLOR_ATTACHMENT2, gEmissiveFlags_.Id());
    gbufferFbo_.AttachTexture(GL_COLOR_ATTACHMENT3, gEntityId_.Id());
    gbufferFbo_.AttachTexture(GL_DEPTH_ATTACHMENT, gDepth_.Id());
    const GLenum gDrawBufs[4] = {
        GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3
    };
    glNamedFramebufferDrawBuffers(gbufferFbo_.Id(), 4, gDrawBufs);

    hdrColor_.Create(GL_TEXTURE_2D, "Tex_HDR_Color");
    hdrColor_.Storage2D(1, GL_RGBA16F, width_, height_);
    hdrColor_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    hdrColor_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    hdrColor_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    hdrColor_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    sceneColorCopy_.Create(GL_TEXTURE_2D, "Tex_SceneColorCopy_HDR");
    sceneColorCopy_.Storage2D(1, GL_RGBA16F, width_, height_);
    sceneColorCopy_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    sceneColorCopy_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    sceneColorCopy_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    sceneColorCopy_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    const GLenum singleDrawBuf[1] = {GL_COLOR_ATTACHMENT0};
    hdrFbo_.Create("FBO_HDR");
    hdrFbo_.AttachTexture(GL_COLOR_ATTACHMENT0, hdrColor_.Id());
    glNamedFramebufferDrawBuffers(hdrFbo_.Id(), 1, singleDrawBuf);

    waterFbo_.Create("FBO_WaterForward");
    waterFbo_.AttachTexture(GL_COLOR_ATTACHMENT0, hdrColor_.Id());
    waterFbo_.AttachTexture(GL_DEPTH_ATTACHMENT, gDepth_.Id());
    glNamedFramebufferDrawBuffers(waterFbo_.Id(), 1, singleDrawBuf);

    ldrColor_.Create(GL_TEXTURE_2D, "Tex_LDR_Display");
    ldrColor_.Storage2D(1, GL_RGBA8, width_, height_);
    ldrColor_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    ldrColor_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ldrColor_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    ldrColor_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    ldrFbo_.Create("FBO_LDR");
    ldrFbo_.AttachTexture(GL_COLOR_ATTACHMENT0, ldrColor_.Id());
    glNamedFramebufferDrawBuffers(ldrFbo_.Id(), 1, singleDrawBuf);

    blackboard_.SetTexture("GAlbedo", gAlbedoRough_.Id());
    blackboard_.SetTexture("GNormal", gNormalMetal_.Id());
    blackboard_.SetTexture("GEmissive", gEmissiveFlags_.Id());
    blackboard_.SetTexture("GEntityId", gEntityId_.Id());
    blackboard_.SetTexture("GDepth", gDepth_.Id());
    blackboard_.SetTexture("DepthCopy", depthCopy_.Id());
    blackboard_.SetTexture("CSMArray", csmArray_.Id());
    blackboard_.SetTexture("HDRColor", hdrColor_.Id());
    blackboard_.SetTexture("SceneCopy", sceneColorCopy_.Id());
    blackboard_.SetTexture("LDRColor", ldrColor_.Id());
}

void SceneRenderer::Resize(int width, int height) {
    width = std::max(width, 64);
    height = std::max(height, 64);
    // Always resync shared PostFxPasses (HelioclastRenderer Inspector may have resized it!)
    postFx_.Resize(width, height);
    if (width == width_ && height == height_) {
        return;
    }
    AllocateRenderTargets(width, height);
    volumetric_.Resize(width, height);
}

void SceneRenderer::RebuildIsland(uint64_t seed, bool fillOcean, sim::IslandArchetype archetype) {
    sim::IslandParams params;
    params.seed = seed;
    params.archetype = archetype;
    params.gridResolution = 512;
    params.worldSize = 768.0f;
    params.maxElevation = 94.0f;
    params.seabedDepth = -16.0f;
    params.seaLevel = 0.0f;

    LoadGeneratedIsland(sim::GenerateVolcanicIsland(params), fillOcean);
}

void SceneRenderer::LoadGeneratedIsland(sim::IslandHeightfield&& hf, bool fillOcean) {
    heightfield_ = std::move(hf);
    fluidSim_.LoadIsland(heightfield_, fillOcean);
    propInstancer_.BuildFromIsland(heightfield_);
    csmForceAllCascades_ = true;

    entities_.clear();
    risingHuts_.clear();
    passageOpen_ = false;
    passagePos_ = heightfield_.stats.passageSpot;

    // Entity 1: GPU-displaced 512x512 live volcanic continent terrain
    entities_.push_back(SceneEntity{
        1u, "Volcanic Continent", glm::mat4(1.0f),
        glm::vec3(1.0f), 0.78f, glm::vec3(0.0f), 0.02f,
        1u, true, false, &terrainGridMesh_
    });

    // Entity 2: Distant Horizon Archipelago Mountain Silhouettes
    entities_.push_back(SceneEntity{
        2u, "Horizon Archipelago", glm::mat4(1.0f),
        glm::vec3(1.0f), 0.92f, glm::vec3(0.0f), 0.0f,
        0u, false, false, &horizonRingMesh_
    });

    // Place Elemental Totem Shrines & Rising Totem-Village Huts (grow when awakened!)
    uint32_t nextId = 10u;
    const glm::vec2 totemHutOffs[2] = {{-7.2f, 4.5f}, {7.2f, 4.5f}};
    for (size_t ti = 0; ti < heightfield_.stats.totems.size(); ++ti) {
        const auto& ts = heightfield_.stats.totems[ti];
        entities_.push_back(SceneEntity{
            nextId++, ts.name,
            glm::translate(glm::mat4(1.0f), glm::vec3(ts.pos.x, ts.pos.y - 0.12f, ts.pos.z)),
            glm::vec3(1.0f), 0.42f, glm::vec3(0.0f), 0.18f,
            0u, true, true, &totemMesh_
        });
        for (int h = 0; h < 2; ++h) {
            float hx = ts.pos.x + totemHutOffs[h].x;
            float hz = ts.pos.z + totemHutOffs[h].y;
            float hy = std::max(heightfield_.SampleHeight(hx, hz), ts.pos.y) + 0.05f;
            float yaw = std::atan2(ts.pos.x - hx, ts.pos.z - hz);
            size_t eIdx = entities_.size();
            entities_.push_back(SceneEntity{
                nextId++, ts.name + " Outpost " + std::to_string(h + 1),
                glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(hx, hy - 3.0f, hz)), glm::vec3(0.001f)),
                glm::vec3(1.0f), 0.74f, glm::vec3(0.0f), 0.04f,
                0u, true, false, &hutMesh_
            });
            risingHuts_.push_back(RisingHutRef{eIdx, ti, glm::vec3(hx, hy, hz), yaw});
        }
    }

    // Ancient Passage Stone Portal
    entities_.push_back(SceneEntity{
        nextId++, "Ancient Passage Portal",
        glm::translate(glm::mat4(1.0f), glm::vec3(passagePos_.x, passagePos_.y - 0.15f, passagePos_.z)),
        glm::vec3(1.0f), 0.55f, glm::vec3(0.0f), 0.12f,
        0u, true, true, &passagePortalMesh_
    });

    // Carved Stone Spring Shrine Landmark (marks roaring waterfall headwaters!)
    if (heightfield_.stats.hasSpringShrine) {
        const glm::vec3& sp = heightfield_.stats.springSpot;
        entities_.push_back(SceneEntity{
            nextId++, "Waterfall Spring Shrine",
            glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(sp.x, sp.y - 0.15f, sp.z)), glm::vec3(0.62f)),
            glm::vec3(0.45f, 0.85f, 1.0f), 0.45f, glm::vec3(0.18f, 0.82f, 1.0f), 0.15f,
            0u, true, true, &passagePortalMesh_
        });
    }

    // Interactive Hydro-Pods & Ember-Pods
    for (size_t pi = 0; pi < heightfield_.stats.naturePods.size(); ++pi) {
        const auto& np = heightfield_.stats.naturePods[pi];
        entities_.push_back(SceneEntity{
            nextId++, (np.kind == 0u) ? "Hydro-Pod" : "Ember-Pod",
            glm::translate(glm::mat4(1.0f), np.pos),
            glm::vec3(1.0f), 0.52f, glm::vec3(0.0f), 0.08f,
            0u, true, false, (np.kind == 0u) ? &hydroPodMesh_ : &emberPodMesh_
        });
    }

    // Place Multi-Village Settlements (1..3 per island: Plaza + 3 Huts + Coastal Wooden Pier each!)
    const glm::vec2 hutOffsets[3] = {
        {-6.4f, -3.2f},
        { 6.2f, -3.5f},
        {-0.4f, -7.2f}
    };
    for (size_t vi = 0; vi < heightfield_.stats.villages.size(); ++vi) {
        const auto& vs = heightfield_.stats.villages[vi];
        entities_.push_back(SceneEntity{
            nextId++, vs.name + " Plaza",
            glm::translate(glm::mat4(1.0f), glm::vec3(vs.center.x, vs.center.y - 0.06f, vs.center.z)),
            glm::vec3(1.0f), 0.76f, glm::vec3(0.0f), 0.04f,
            0u, true, true, &plazaMesh_
        });
        for (int i = 0; i < 3; ++i) {
            float hx = vs.center.x + hutOffsets[i].x;
            float hz = vs.center.z + hutOffsets[i].y;
            float hy = std::max(heightfield_.SampleHeight(hx, hz), vs.center.y) + 0.06f;
            float facePlazaYaw = std::atan2(vs.center.x - hx, vs.center.z - hz);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(hx, hy, hz));
            m = glm::rotate(m, facePlazaYaw, glm::vec3(0.0f, 1.0f, 0.0f));
            entities_.push_back(SceneEntity{
                nextId++,
                vs.name + " Hut " + std::to_string(i + 1),
                m,
                glm::vec3(1.0f), 0.74f, glm::vec3(0.0f), 0.04f,
                0u, true, true, &hutMesh_
            });
        }
        glm::mat4 pierMat = glm::translate(glm::mat4(1.0f), glm::vec3(vs.pierPos.x, heightfield_.params.seaLevel + 0.12f, vs.pierPos.z));
        pierMat = glm::rotate(pierMat, vs.pierYawRad, glm::vec3(0.0f, 1.0f, 0.0f));
        entities_.push_back(SceneEntity{
            nextId++, vs.name + " Pier",
            pierMat,
            glm::vec3(1.0f), 0.72f, glm::vec3(0.0f), 0.05f,
            0u, true, true, &pierMesh_
        });
    }

    Logger::Instance().Info(
        std::string("Generated 512x512 ") + sim::ArchetypeName(heightfield_.params.archetype) +
        " (seed=" + std::to_string(heightfield_.params.seed) +
        ", villages=" + std::to_string(heightfield_.stats.villages.size()) +
        ", totems=" + std::to_string(heightfield_.stats.totems.size()) +
        ", land=" + std::to_string(static_cast<int>(heightfield_.stats.landFraction * 100.0f)) + "%" +
        ", foliage=" + std::to_string(propInstancer_.TotalInstanceCount()) + ")");
}

void SceneRenderer::UpdateAnimatedAgents(
    const std::vector<rhi::AnimAgentGPU>& agents,
    const game::AgentDrawRanges& ranges,
    const std::vector<game::TotemRuntimeState>& totems) {
    constexpr uint32_t kMaxAnimAgents = 256u;
    auto clampRange = [](uint32_t& off, uint32_t& cnt) {
        if (off >= kMaxAnimAgents) {
            off = 0u;
            cnt = 0u;
        } else if (off + cnt > kMaxAnimAgents) {
            cnt = kMaxAnimAgents - off;
        }
    };
    agentRanges_ = ranges;
    clampRange(agentRanges_.villagerOffset, agentRanges_.villagerCount);
    clampRange(agentRanges_.canoeOffset, agentRanges_.canoeCount);
    clampRange(agentRanges_.birdOffset, agentRanges_.birdCount);
    clampRange(agentRanges_.crystalOffset, agentRanges_.crystalCount);
    if (!agents.empty() && ssboAnimAgents_) {
        size_t count = std::min<size_t>(agents.size(), kMaxAnimAgents);
        ssboAnimAgents_.SubData(0, static_cast<GLsizeiptr>(count * sizeof(rhi::AnimAgentGPU)), agents.data());
    }
    awakenedBeams_.clear();
    bool allAwakened = !totems.empty();
    for (const auto& t : totems) {
        if (t.awakened) {
            awakenedBeams_.push_back(AwakenedBeam{t.pos + glm::vec3(0.0f, 4.5f, 0.0f), t.color});
        } else {
            allAwakened = false;
        }
    }
    passageOpen_ = allAwakened;
    if (passageOpen_) {
        awakenedBeams_.push_back(AwakenedBeam{passagePos_ + glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.28f, 0.94f, 1.0f)});
    }
    for (const auto& rh : risingHuts_) {
        if (rh.entityIdx < entities_.size() && rh.totemIdx < totems.size()) {
            float p = std::clamp(totems[rh.totemIdx].buildProgress, 0.0f, 1.0f);
            float ease = (p <= 0.001f) ? 0.001f : (1.0f - std::pow(1.0f - p, 3.0f));
            glm::mat4 m = glm::translate(glm::mat4(1.0f), rh.basePos - glm::vec3(0.0f, (1.0f - ease) * 3.5f, 0.0f));
            m = glm::rotate(m, rh.yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(ease));
            entities_[rh.entityIdx].transform = m;
        }
    }
}

void SceneRenderer::StepFluidTick(const RenderConfig& config, rhi::ShaderManager& shaders, rhi::GpuProfiler* profiler) {
    if (!config.waterSimRunning) return;
    if (profiler) {
        glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 100, -1, "P00_FluidSim_VirtualPipes");
        profiler->BeginPass("P00_FluidSim_VirtualPipes");
    }
    fluidSim_.StepTick(config, shaders);
    if (profiler) {
        profiler->EndPass();
        glPopDebugGroup();
    }
}

void SceneRenderer::ComputeCsmMatrices(const Camera& camera, const RenderConfig& config, const glm::vec3& sunDir) {
    const float nearP = std::max(camera.NearPlane(), 1.0f);
    const float farP = std::min(camera.FarPlane(), std::max(camera.Distance() * 3.0f, 950.0f));
    const float lambda = std::clamp(config.csmLambda * 0.78f, 0.1f, 0.90f);

    float splits[rhi::kCsmCascadeCount + 1];
    splits[0] = nearP;
    for (int i = 1; i <= rhi::kCsmCascadeCount; ++i) {
        float p = static_cast<float>(i) / static_cast<float>(rhi::kCsmCascadeCount);
        float logSplit = nearP * std::pow(farP / nearP, p);
        float uniSplit = nearP + (farP - nearP) * p;
        splits[i] = lambda * logSplit + (1.0f - lambda) * uniSplit;
    }
    cascadeSplits_ = glm::vec4(splits[1], splits[2], splits[3], splits[4]);

    const glm::mat4 camView = camera.GetView();
    const glm::vec3 upAxis = (std::abs(sunDir.y) > 0.98f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);

    for (int c = 0; c < rhi::kCsmCascadeCount; ++c) {
        glm::mat4 sliceProj = glm::perspectiveRH_ZO(glm::radians(camera.FovYDeg()), camera.Aspect(), splits[c], splits[c + 1]);
        glm::mat4 invSliceVP = glm::inverse(sliceProj * camView);

        glm::vec3 corners[8];
        glm::vec3 center(0.0f);
        int idx = 0;
        for (int z = 0; z < 2; ++z) {
            for (int y = 0; y < 2; ++y) {
                for (int x = 0; x < 2; ++x) {
                    glm::vec4 pt = invSliceVP * glm::vec4(
                        x ? 1.0f : -1.0f,
                        y ? 1.0f : -1.0f,
                        z ? 1.0f : 0.0f,
                        1.0f);
                    corners[idx] = glm::vec3(pt) / pt.w;
                    center += corners[idx];
                    ++idx;
                }
            }
        }
        center *= (1.0f / 8.0f);

        float radius = 0.0f;
        for (int k = 0; k < 8; ++k) {
            radius = std::max(radius, glm::length(corners[k] - center));
        }
        radius = std::ceil(radius * 16.0f) / 16.0f;

        const float pullback = radius * std::max(config.csmZMult, 2.0f);
        glm::mat4 lightView = glm::lookAtRH(center + sunDir * pullback, center, upAxis);
        glm::mat4 lightOrtho = glm::orthoRH_ZO(-radius, radius, -radius, radius, 0.5f, pullback + radius * 2.5f);

        glm::mat4 shadowMat = lightOrtho * lightView;
        glm::vec4 shadowOrigin = shadowMat * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        shadowOrigin *= (static_cast<float>(csmResolution_) * 0.5f);
        glm::vec4 roundedOrigin = glm::round(shadowOrigin);
        glm::vec4 roundOffset = (roundedOrigin - shadowOrigin) * (2.0f / static_cast<float>(csmResolution_));
        lightOrtho[3][0] += roundOffset.x;
        lightOrtho[3][1] += roundOffset.y;

        lightSpaceMatrices_[c] = lightOrtho * lightView;
    }
}

void SceneRenderer::UploadCameraAndLighting(const Camera& camera, const RenderConfig& config, double simTime) {
    rhi::CameraUBO camUbo{};
    camUbo.view = camera.GetView();
    camUbo.proj = camera.GetReversedZProj();
    camUbo.viewProj = camUbo.proj * camUbo.view;
    camUbo.invViewProj = glm::inverse(camUbo.viewProj);
    camUbo.cameraPosNear = glm::vec4(camera.Position(), camera.NearPlane());
    camUbo.viewportFarTime = glm::vec4(
        static_cast<float>(width_),
        static_cast<float>(height_),
        camera.FarPlane(),
        static_cast<float>(simTime));
    camera.ExtractFrustumPlanes(camUbo.frustumPlanes);
    uboCamera_.SubData(0, sizeof(camUbo), &camUbo);

    currentSunDir_ = SunDirectionFromAngles(config.sunAzimuthDeg, config.sunElevationDeg);
    if (glm::dot(currentSunDir_, lastCsmSunDir_) < 0.9999f) {
        csmForceAllCascades_ = true;
        lastCsmSunDir_ = currentSunDir_;
    }
    ComputeCsmMatrices(camera, config, currentSunDir_);
    const bool staggerCsm = config.staggerFarCsm && !csmForceAllCascades_;
    for (int c = 0; c < rhi::kCsmCascadeCount; ++c) {
        bool willRender = !staggerCsm || c < 2 || (((csmFrameCounter_ + static_cast<uint32_t>(c)) & 1u) == 0u);
        csmRenderThisFrame_[c] = willRender;
        if (willRender) {
            renderedLightSpaceMatrices_[c] = lightSpaceMatrices_[c];
        }
    }

    float dayT = std::clamp((currentSunDir_.y + 0.08f) / 0.52f, 0.0f, 1.0f);
    float nightT = std::clamp((-currentSunDir_.y + 0.04f) / 0.20f, 0.0f, 1.0f);
    glm::vec3 zenithDay   = glm::vec3(0.08f, 0.25f, 0.58f);
    glm::vec3 zenithDusk  = glm::vec3(0.05f, 0.07f, 0.16f);
    glm::vec3 zenithNight = glm::vec3(0.018f, 0.032f, 0.076f);
    glm::vec3 zenith = glm::mix(glm::mix(zenithDusk, zenithDay, dayT), zenithNight, nightT);

    glm::vec3 horizDay   = glm::vec3(0.52f, 0.72f, 0.90f);
    glm::vec3 horizDusk  = glm::vec3(0.70f, 0.29f, 0.13f);
    glm::vec3 horizNight = glm::vec3(0.038f, 0.062f, 0.115f);
    glm::vec3 horizon = glm::mix(glm::mix(horizDusk, horizDay, dayT), horizNight, nightT);

    glm::vec3 sunCol = glm::mix(glm::vec3(1.0f, 0.46f, 0.18f), glm::vec3(1.0f, 0.95f, 0.86f), dayT);

    rhi::LightingUBO lightUbo{};
    for (int c = 0; c < rhi::kCsmCascadeCount; ++c) {
        lightUbo.lightSpaceMatrices[c] = renderedLightSpaceMatrices_[c];
    }
    lightUbo.cascadeSplits = cascadeSplits_;
    lightUbo.sunDirIntensity = glm::vec4(currentSunDir_, config.sunIntensity);
    lightUbo.sunColor = glm::vec4(sunCol, config.enableCSM ? 1.0f : 0.0f);
    lightUbo.skyZenith = glm::vec4(zenith, config.shadowBiasBase);
    lightUbo.skyHorizon = glm::vec4(horizon, config.shadowSlopeBias);
    lightUbo.groundAmbient = glm::vec4(
        glm::mix(glm::vec3(0.08f, 0.07f, 0.06f), glm::vec3(0.01f, 0.012f, 0.018f), nightT),
        heightfield_.params.seaLevel);
    lightUbo.featureFlags = glm::vec4(
        config.enableIBL ? 1.0f : 0.0f,
        config.enableGTAO ? 1.0f : 0.0f,
        config.enableVolumetrics ? 1.0f : 0.0f,
        static_cast<float>(static_cast<int>(config.quality)));
    uboLighting_.SubData(0, sizeof(lightUbo), &lightUbo);

    lastSimTime_ = simTime;
    rhi::PostFxUBO postUbo{};
    postUbo.params = glm::vec4(
        config.exposure,
        config.enableAgX ? 1.0f : 0.0f,
        static_cast<float>(static_cast<int>(config.debugView)),
        0.0f);
    postUbo.nearFarBloom = glm::vec4(
        camera.NearPlane(),
        camera.FarPlane(),
        config.enableBloom ? 1.0f : 0.0f,
        config.bloomMix);
    postUbo.cinematicFx = glm::vec4(
        config.visorOpen,
        config.visorGlitch,
        config.lightningFlash,
        config.lightningAzimuth);
    uboPostFx_.SubData(0, sizeof(postUbo), &postUbo);

    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboCamera, uboCamera_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboLighting, uboLighting_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboObject, uboObject_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboPostFx, uboPostFx_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboFluidSim, fluidSim_.UboId());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboBrush, fluidSim_.BrushUboId());
}

void SceneRenderer::BuildRenderGraph(rhi::ShaderManager& /*shaders*/) {
    graph_.Clear();

    // Pass 1: Parallel Compute Split-Sum IBL Sky/Irradiance/Prefilter Bake (on sun angle change)
    graph_.AddPass(
        "P01_ComputeIBL_Bake",
        [this]() { return activeConfig_ && activeConfig_->enableIBL; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            iblBaker_.BakeIfNeeded(currentSunDir_, *activeShaders_, uboPostFx_, false);
        });

    // Pass 1b: GPU Frustum Culling for Multi-Draw Indirect Tropical Foliage & Basalt Rocks
    graph_.AddPass(
        "P01b_MDI_FoliageCull",
        [this]() { return activeConfig_ && activeConfig_->enableFoliage; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            propInstancer_.CullFrustum(*activeShaders_);
        });

    // Pass 2: 4-Cascade Texel-Snapped Forward-Z Shadow Maps (Displaced Terrain + Props + MDI Foliage)
    graph_.AddPass(
        "P02_CascadedShadowMaps",
        [this]() { return activeConfig_ && activeConfig_->enableCSM; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            GLuint progProp = activeShaders_->Get("csm_depth");
            GLuint progTerrain = activeShaders_->Get("terrain_csm");
            if (progProp == 0 || progTerrain == 0) return;

            glBindFramebuffer(GL_FRAMEBUFFER, csmFbo_.Id());
            glViewport(0, 0, csmResolution_, csmResolution_);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LESS);
            glDisable(GL_CULL_FACE);

            glBindTextureUnit(rhi::kTexBedrockH, fluidSim_.BedrockTextureId());
            glBindTextureUnit(rhi::kTexSandH, fluidSim_.SandTextureId());

            const int maxFoliageCascade = (activeConfig_->quality == GraphicsQuality::Low) ? 1 : 2;
            rhi::PostFxUBO cascadeSelector{};
            for (int c = 0; c < rhi::kCsmCascadeCount; ++c) {
                // On Low/Medium, alternate far cascades (c=2, c=3) every other frame using cached matrices (zero shadow swim!)
                if (!csmRenderThisFrame_[c]) {
                    continue;
                }
                csmFbo_.AttachTextureLayer(GL_DEPTH_ATTACHMENT, csmArray_.Id(), 0, c);
                const float clearDepthOne = 1.0f;
                glClearNamedFramebufferfv(csmFbo_.Id(), GL_DEPTH, 0, &clearDepthOne);

                cascadeSelector.params.w = static_cast<float>(c);
                uboPostFx_.SubData(0, sizeof(cascadeSelector), &cascadeSelector);

                for (const auto& e : entities_) {
                    if (!e.castsShadow || !e.mesh || !e.mesh->Valid()) continue;
                    if (e.materialMode == 1u) {
                        // Use 192x192 shadow grid (4x fewer triangles than 384x384, visually identical in shadow map!)
                        glUseProgram(progTerrain);
                        terrainGridMeshLow_.Draw();
                    } else {
                        glUseProgram(progProp);
                        rhi::ObjectUBO obj{};
                        obj.model = e.transform;
                        uboObject_.SubData(0, sizeof(obj), &obj);
                        e.mesh->Draw();
                    }
                }

                if (activeConfig_->enableFoliage && c <= maxFoliageCascade) {
                    propInstancer_.DrawCSM(*activeShaders_, fluidSim_.BedrockTextureId(), fluidSim_.SandTextureId(), c, uboPostFx_);
                }
                if (c <= 1 && ssboAnimAgents_) {
                    if (GLuint progAgentCsm = activeShaders_->Get("agent_csm")) {
                        glUseProgram(progAgentCsm);
                        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboAnimAgents, ssboAnimAgents_.Id());
                        glBindTextureUnit(rhi::kTexWaterH, fluidSim_.WaterTextureId());
                        auto drawAgentShadow = [&](const ProceduralMesh& m, uint32_t offset, uint32_t cnt) {
                            if (cnt == 0 || !m.Valid()) return;
                            rhi::ObjectUBO obj{};
                            obj.entityFlags.z = offset;
                            uboObject_.SubData(0, sizeof(obj), &obj);
                            m.DrawInstanced(cnt);
                        };
                        drawAgentShadow(villagerMesh_, agentRanges_.villagerOffset, agentRanges_.villagerCount);
                        drawAgentShadow(canoeMesh_,    agentRanges_.canoeOffset,    agentRanges_.canoeCount);
                        drawAgentShadow(seabirdMesh_,  agentRanges_.birdOffset,     agentRanges_.birdCount);
                    }
                }
            }
            csmForceAllCascades_ = false;
            ++csmFrameCounter_;
        });

    // Pass 3: Reversed-Z Deferred G-Buffer + GL_R32UI Entity ID (GPU Terrain + Architectural Props + MDI Foliage)
    graph_.AddPass(
        "P03_DeferredGBuffer_ReversedZ",
        []() { return true; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            GLuint progProp = activeShaders_->Get("gbuffer_mesh");
            GLuint progTerrain = activeShaders_->Get("terrain_displaced");
            if (progProp == 0 || progTerrain == 0) return;

            glBindFramebuffer(GL_FRAMEBUFFER, gbufferFbo_.Id());
            glViewport(0, 0, width_, height_);

            const float clearZero4[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            const GLuint clearEntityZero[4] = {0u, 0u, 0u, 0u};
            const float clearDepthZero = 0.0f;
            glClearNamedFramebufferfv(gbufferFbo_.Id(), GL_COLOR, 0, clearZero4);
            glClearNamedFramebufferfv(gbufferFbo_.Id(), GL_COLOR, 1, clearZero4);
            glClearNamedFramebufferfv(gbufferFbo_.Id(), GL_COLOR, 2, clearZero4);
            glClearNamedFramebufferuiv(gbufferFbo_.Id(), GL_COLOR, 3, clearEntityZero);
            glClearNamedFramebufferfv(gbufferFbo_.Id(), GL_DEPTH, 0, &clearDepthZero);

            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_GREATER);
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);

            if (activeConfig_->wireframe) {
                glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            }

            // Bind live GPU simulation layers for terrain displacement & triplanar material blending
            glBindTextureUnit(rhi::kTexBedrockH, fluidSim_.BedrockTextureId());
            glBindTextureUnit(rhi::kTexSandH, fluidSim_.SandTextureId());
            glBindTextureUnit(rhi::kTexObsidian, fluidSim_.ObsidianTextureId());
            glBindTextureUnit(rhi::kTexWaterH, fluidSim_.WaterTextureId());
            glBindTextureUnit(rhi::kTexVegFireWet, fluidSim_.VegFireWetTextureId());

            const ProceduralMesh& activeGrid =
                (activeConfig_->quality == GraphicsQuality::Low)    ? terrainGridMeshLow_ :
                (activeConfig_->quality == GraphicsQuality::Medium) ? terrainGridMeshMed_ :
                                                                      terrainGridMesh_;

            for (const auto& e : entities_) {
                if (!e.mesh || !e.mesh->Valid()) continue;
                rhi::ObjectUBO obj{};
                obj.model = e.transform;
                obj.baseColorRough = glm::vec4(e.baseColor, e.roughness);
                obj.emissiveMetal = glm::vec4(e.emissive, e.metallic);
                obj.entityFlags = glm::uvec4(e.id, e.materialMode, 0u, 0u);
                uboObject_.SubData(0, sizeof(obj), &obj);

                if (e.materialMode == 1u) {
                    glUseProgram(progTerrain);
                    activeGrid.Draw();
                } else {
                    glUseProgram(progProp);
                    e.mesh->Draw();
                }
            }

            // Single-call MDI foliage & basalt boulders with clean neutral ObjectUBO
            if (activeConfig_->enableFoliage) {
                rhi::ObjectUBO foliageObj{};
                foliageObj.model = glm::mat4(1.0f);
                foliageObj.baseColorRough = glm::vec4(1.0f, 1.0f, 1.0f, 0.64f);
                foliageObj.emissiveMetal = glm::vec4(0.0f, 0.0f, 0.0f, 0.02f);
                foliageObj.entityFlags = glm::uvec4(0u, 3u, 0u, 0u);
                uboObject_.SubData(0, sizeof(foliageObj), &foliageObj);

                // Pre-built double-sided quads already have front+back winding — keep CULL_FACE enabled to prevent Z-fighting!
                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);
                propInstancer_.DrawGBuffer(
                    *activeShaders_,
                    fluidSim_.BedrockTextureId(),
                    fluidSim_.SandTextureId(),
                    fluidSim_.VegFireWetTextureId());
            }

            // Living Tribal Villagers, Shamans, Outrigger Canoes, Seabirds & Spinning Totem Crystals
            if (GLuint progAgent = activeShaders_->Get("agent_anim"); progAgent != 0 && ssboAnimAgents_) {
                glUseProgram(progAgent);
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboAnimAgents, ssboAnimAgents_.Id());
                glBindTextureUnit(rhi::kTexBedrockH, fluidSim_.BedrockTextureId());
                glBindTextureUnit(rhi::kTexSandH, fluidSim_.SandTextureId());
                glBindTextureUnit(rhi::kTexWaterH, fluidSim_.WaterTextureId());

                auto drawAnimBucket = [&](const ProceduralMesh& mesh, uint32_t offset, uint32_t cnt) {
                    if (cnt == 0 || !mesh.Valid()) return;
                    rhi::ObjectUBO obj{};
                    obj.baseColorRough = glm::vec4(1.0f, 1.0f, 1.0f, 0.58f);
                    obj.emissiveMetal  = glm::vec4(0.0f, 0.0f, 0.0f, 0.05f);
                    obj.entityFlags    = glm::uvec4(0u, 4u, offset, 0u);
                    uboObject_.SubData(0, sizeof(obj), &obj);
                    mesh.DrawInstanced(cnt);
                };

                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);
                drawAnimBucket(villagerMesh_,     agentRanges_.villagerOffset, agentRanges_.villagerCount);
                drawAnimBucket(canoeMesh_,        agentRanges_.canoeOffset,    agentRanges_.canoeCount);
                drawAnimBucket(seabirdMesh_,      agentRanges_.birdOffset,     agentRanges_.birdCount);
                drawAnimBucket(totemCrystalMesh_, agentRanges_.crystalOffset,  agentRanges_.crystalCount);
            }

            if (activeConfig_->wireframe) {
                glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            }
        });

    // Pass 4: Half-Res Compute GTAO + Bilateral Blur
    graph_.AddPass(
        "P04_ScreenSpace_GTAO",
        [this]() { return activeConfig_ && activeConfig_->enableGTAO; },
        [this](rhi::RenderBlackboard& bb) {
            postFx_.ExecuteGTAO(bb.GetTexture("GDepth"), bb.GetTexture("GNormal"), *activeShaders_);
        });

    // Pass 5: Deferred PBR + Compute Split-Sum IBL + GTAO + 4-Cascade CSM + Lava Bounce Light
    graph_.AddPass(
        "P05_DeferredLighting_IBL",
        []() { return true; },
        [this](rhi::RenderBlackboard& bb) {
            GLuint prog = activeShaders_->Get("deferred_lighting");
            if (prog == 0) return;

            // Restore cinematicFx UBO (CSM pass reused uboPostFx_ for cascade selector)
            if (activeConfig_ && activeCamera_) {
                rhi::PostFxUBO fxUbo{};
                fxUbo.params = glm::vec4(
                    activeConfig_->exposure,
                    activeConfig_->enableAgX ? 1.0f : 0.0f,
                    static_cast<float>(static_cast<int>(activeConfig_->debugView)),
                    0.0f);
                fxUbo.nearFarBloom = glm::vec4(
                    activeCamera_->NearPlane(),
                    activeCamera_->FarPlane(),
                    activeConfig_->enableBloom ? 1.0f : 0.0f,
                    activeConfig_->bloomMix);
                fxUbo.cinematicFx = glm::vec4(
                    activeConfig_->visorOpen,
                    activeConfig_->visorGlitch,
                    activeConfig_->lightningFlash,
                    activeConfig_->lightningAzimuth);
                uboPostFx_.SubData(0, sizeof(fxUbo), &fxUbo);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_.Id());
            glViewport(0, 0, width_, height_);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            glDisable(GL_CULL_FACE);
            glDisable(GL_BLEND);

            glBindTextureUnit(rhi::kTexGAlbedo, bb.GetTexture("GAlbedo"));
            glBindTextureUnit(rhi::kTexGNormal, bb.GetTexture("GNormal"));
            glBindTextureUnit(rhi::kTexGEmissive, bb.GetTexture("GEmissive"));
            glBindTextureUnit(rhi::kTexGDepth, bb.GetTexture("GDepth"));
            glBindTextureUnit(rhi::kTexCsmArray, bb.GetTexture("CSMArray"));
            glBindTextureUnit(rhi::kTexIrradianceCube, iblBaker_.IrradianceCubeId());
            glBindTextureUnit(rhi::kTexPrefilterCube, iblBaker_.PrefilterCubeId());
            glBindTextureUnit(rhi::kTexBrdfLut, iblBaker_.BrdfLutId());
            glBindTextureUnit(rhi::kTexGtao, activeConfig_->enableGTAO ? postFx_.GtaoTextureId() : bb.FallbackWhite());
            glBindTextureUnit(rhi::kTexLavaHT, fluidSim_.LavaTextureId());
            glBindTextureUnit(rhi::kTexObsidian, fluidSim_.ObsidianTextureId());

            glUseProgram(prog);
            glBindVertexArray(fullscreenVao_.Id());
            glDrawArrays(GL_TRIANGLES, 0, 3);
        });

    // Pass 5b: Incandescent Viscous Molten Lava Surface (depth-tested & depth-writing before water refraction!)
    graph_.AddPass(
        "P05b_MoltenLava_Forward",
        [this]() { return activeConfig_ && activeConfig_->enableLava; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            GLuint prog = activeShaders_->Get("lava_surface");
            if (prog == 0) return;

            glBindFramebuffer(GL_FRAMEBUFFER, waterFbo_.Id());
            glViewport(0, 0, width_, height_);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_GREATER);
            glDepthMask(GL_TRUE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_CULL_FACE);

            glBindTextureUnit(rhi::kTexBedrockH, fluidSim_.BedrockTextureId());
            glBindTextureUnit(rhi::kTexSandH, fluidSim_.SandTextureId());
            glBindTextureUnit(rhi::kTexLavaHT, fluidSim_.LavaTextureId());
            glBindTextureUnit(rhi::kTexLavaVel, fluidSim_.LavaVelTextureId());
            glBindTextureUnit(rhi::kTexPrefilterCube, iblBaker_.PrefilterCubeId());

            glUseProgram(prog);
            const ProceduralMesh& lavaGrid =
                (activeConfig_->quality == GraphicsQuality::Low) ? terrainGridMeshLow_ :
                (activeConfig_->quality == GraphicsQuality::Medium) ? terrainGridMeshMed_ :
                                                                      terrainGridMesh_;
            lavaGrid.Draw();
            glDisable(GL_BLEND);
        });

    // Pass 6: Dynamic GPU Shallow-Water Surface with Real Screen-Space Refraction, Voronoi Caustics, & Soliton Foam
    graph_.AddPass(
        "P06_DynamicWater_Refracted",
        [this]() { return activeConfig_ && activeConfig_->enableWater; },
        [this](rhi::RenderBlackboard& bb) {
            GLuint prog = activeShaders_->Get("water_surface");
            if (prog == 0) return;

            // Zero feedback loop: copy HDR color & Reversed-Z depth before binding waterFbo_!
            glCopyImageSubData(
                hdrColor_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                sceneColorCopy_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                width_, height_, 1);
            glCopyImageSubData(
                gDepth_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                depthCopy_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                width_, height_, 1);

            glBindFramebuffer(GL_FRAMEBUFFER, waterFbo_.Id());
            glViewport(0, 0, width_, height_);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_GREATER);
            // Depth writes + backface culling prevent tsunami crests from being overwritten by
            // distant ocean skirt or back-slopes, AND stop godrays from marching underwater!
            glDepthMask(GL_TRUE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);

            glBindTextureUnit(rhi::kTexBedrockH, fluidSim_.BedrockTextureId());
            glBindTextureUnit(rhi::kTexSandH, fluidSim_.SandTextureId());
            glBindTextureUnit(rhi::kTexWaterH, fluidSim_.WaterTextureId());
            glBindTextureUnit(rhi::kTexWaterVel, fluidSim_.WaterVelTextureId());
            glBindTextureUnit(rhi::kTexCsmArray, bb.GetTexture("CSMArray"));
            glBindTextureUnit(rhi::kTexSceneCopy, sceneColorCopy_.Id());
            glBindTextureUnit(rhi::kTexGDepth, depthCopy_.Id());
            glBindTextureUnit(rhi::kTexPrefilterCube, iblBaker_.PrefilterCubeId());

            if (activeConfig_->wireframe) {
                glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            }

            glUseProgram(prog);

            // 1. Simulated GPU water grid (lagoon, rivers, real Soliton tsunami; LOD-matched to quality tier!)
            rhi::ObjectUBO obj{};
            obj.model = glm::mat4(1.0f);
            obj.entityFlags = glm::uvec4(2u, 2u, 0u, 0u);
            uboObject_.SubData(0, sizeof(obj), &obj);
            const ProceduralMesh& waterGrid =
                (activeConfig_->quality == GraphicsQuality::Low)    ? terrainGridMeshLow_ :
                (activeConfig_->quality == GraphicsQuality::Medium) ? terrainGridMeshMed_ :
                                                                      terrainGridMesh_;
            waterGrid.Draw();

            // 2. Seamless horizon ocean skirt extending to 2800m (open-ocean mode only)
            if (!activeConfig_->closedBasinMode) {
                obj.entityFlags = glm::uvec4(2u, 2u, 1u, 0u);
                uboObject_.SubData(0, sizeof(obj), &obj);
                oceanSkirtMesh_.Draw();
            }

            if (activeConfig_->wireframe) {
                glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            }
            glDisable(GL_BLEND);

            // Refresh depthCopy_ with water surface depth so particles soft-fade against tsunami walls
            glCopyImageSubData(
                gDepth_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                depthCopy_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                width_, height_, 1);
        });

    // Pass 8: 32,768 GPU Particles (Billowing Steam Plumes, Fiery Embers, Tsunami Spray — Premultiplied Alpha!)
    graph_.AddPass(
        "P08_GpuParticles_32k",
        [this]() { return activeConfig_ && activeConfig_->enableParticles; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            GLuint prog = activeShaders_->Get("gpu_particles");
            if (prog == 0) return;

            if (!activeConfig_->enableWater) {
                glCopyImageSubData(
                    gDepth_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                    depthCopy_.Id(), GL_TEXTURE_2D, 0, 0, 0, 0,
                    width_, height_, 1);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, waterFbo_.Id());
            glViewport(0, 0, width_, height_);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_GREATER);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // Premultiplied: clouds blend, embers add!
            glDisable(GL_CULL_FACE);

            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboParticles, fluidSim_.ParticleSsboId());
            glBindTextureUnit(rhi::kTexGDepth, depthCopy_.Id());

            glUseProgram(prog);
            glBindVertexArray(fullscreenVao_.Id());
            const GLsizei particleCount = static_cast<GLsizei>(std::clamp(
                activeConfig_->particleBudget, 1024, static_cast<int>(rhi::kMaxParticles)));
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, particleCount);
            glDisable(GL_BLEND);
        });

    // Pass 8b: "Breath of the World" Terrain-Hugging Brush Ring & Hovering 3D Elemental Orb
    graph_.AddPass(
        "P08b_BreathOrb_And_Ring",
        [this]() { return breathVisible_ && activeConfig_ && !activeConfig_->inspectorOpen; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            glBindFramebuffer(GL_FRAMEBUFFER, waterFbo_.Id());
            glViewport(0, 0, width_, height_);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_GREATER);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glDisable(GL_CULL_FACE);

            // 1. Terrain-hugging glowing procedural ring (hidden during Hangar 3D preview when radius <= 0.1)
            if (breathState_.radius > 0.1f) {
                if (GLuint progRing = activeShaders_->Get("breath_cursor")) {
                    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                    glBindTextureUnit(rhi::kTexBedrockH, fluidSim_.BedrockTextureId());
                    glBindTextureUnit(rhi::kTexSandH, fluidSim_.SandTextureId());
                    glBindTextureUnit(rhi::kTexWaterH, fluidSim_.WaterTextureId());
                    glBindTextureUnit(rhi::kTexLavaHT, fluidSim_.LavaTextureId());
                    glUseProgram(progRing);
                    glBindVertexArray(fullscreenVao_.Id());
                    glDrawArrays(GL_TRIANGLE_STRIP, 0, 98); // 2 * (48 segments + 1)
                }
            }

            // 2. Hovering 3D Geo-Core Unit (Customizable Chassis + Energy Theme) + Ribbon + Vortex!
            glm::vec3 primary(0.14f, 0.88f, 0.66f);   // 0 = Bio-Emerald
            glm::vec3 secondary(0.42f, 1.55f, 1.18f);
            const int themeIdx = activeConfig_ ? std::clamp(activeConfig_->coreColorTheme, 0, 3) : 0;
            if (themeIdx == 1) { // Solar Gold
                primary   = glm::vec3(0.95f, 0.70f, 0.18f);
                secondary = glm::vec3(1.85f, 1.28f, 0.42f);
            } else if (themeIdx == 2) { // Cobalt Plasma
                primary   = glm::vec3(0.24f, 0.68f, 1.00f);
                secondary = glm::vec3(0.68f, 1.38f, 2.00f);
            } else if (themeIdx == 3) { // Rogue Crimson
                primary   = glm::vec3(0.96f, 0.20f, 0.30f);
                secondary = glm::vec3(2.10f, 0.48f, 0.62f);
            }
            if (breathState_.carried == game::BreathMaterial::Sand) {
                primary = glm::vec3(0.74f, 0.54f, 0.22f);
                secondary = glm::vec3(1.10f, 0.82f, 0.36f);
            } else if (breathState_.carried == game::BreathMaterial::Water) {
                primary = glm::vec3(0.08f, 0.56f, 0.84f);
                secondary = glm::vec3(0.32f, 1.15f, 1.55f);
            } else if (breathState_.carried == game::BreathMaterial::Lava) {
                primary = glm::vec3(0.85f, 0.20f, 0.04f);
                secondary = glm::vec3(2.40f, 0.72f, 0.12f);
            } else if (breathState_.carried == game::BreathMaterial::Soil) {
                primary = glm::vec3(0.20f, 0.54f, 0.18f);
                secondary = glm::vec3(0.45f, 1.10f, 0.38f);
            }

            if (breathState_.radius > 0.1f) {
                if (GLuint progVortex = activeShaders_->Get("spirit_vortex"); progVortex != 0) {
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    glDisable(GL_CULL_FACE);
                    glUseProgram(progVortex);

                    // 2a. Continuous 3D Tapered Energy Ribbon Tail (reuses persistent dynamic VBO — zero per-frame alloc!)
                    if (activeCamera_) {
                        spiritRibbonMesh_.UpdateDynamic(
                            "SpiritRibbonDynamic",
                            ProceduralMesh::BuildSpiritRibbonData(breathRibbon_, activeCamera_->Position(), 0.55f + breathOrbRadius_ * 0.14f));
                        rhi::ObjectUBO rObj{};
                        rObj.model = glm::mat4(1.0f);
                        rObj.baseColorRough = glm::vec4(primary, 1.0f);
                        rObj.emissiveMetal  = glm::vec4(secondary, 1.0f);
                        rObj.entityFlags    = glm::uvec4(0u, 0u, 3u, 0u);
                        uboObject_.SubData(0, sizeof(rObj), &rObj);
                        spiritRibbonMesh_.Draw();
                    }

                    // 2b. 3D Swirling Inhale Vortex Funnel or Exhale Pouring Column
                    if (vortexFunnelMesh_.Valid() && breathState_.activeMode > 0) {
                        glm::vec3 groundPt(breathState_.cursorXZ.x, breathState_.cursorY, breathState_.cursorXZ.y);
                        float hSpan = std::max(breathOrbPos_.y - groundPt.y, 3.0f);
                        float baseR = (breathState_.activeMode == 1) ? (breathState_.radius * 0.65f) : (breathOrbRadius_ * 0.82f);
                        rhi::ObjectUBO vObj{};
                        vObj.model = glm::scale(glm::translate(glm::mat4(1.0f), groundPt), glm::vec3(baseR, hSpan, baseR));
                        vObj.baseColorRough = glm::vec4(primary, 1.0f);
                        vObj.emissiveMetal  = glm::vec4(secondary, 1.0f);
                        vObj.entityFlags    = glm::uvec4(0u, 0u, static_cast<uint32_t>(breathState_.activeMode), 0u);
                        uboObject_.SubData(0, sizeof(vObj), &vObj);
                        vortexFunnelMesh_.Draw();
                    }
                }
            }

            const int chassisIdx = activeConfig_ ? std::clamp(activeConfig_->coreChassis, 0, 3) : 0;
            const ProceduralMesh& activeCoreMesh = coreChassisMeshes_[chassisIdx].Valid() ? coreChassisMeshes_[chassisIdx] : breathOrbMesh_;
            if (GLuint progOrb = activeShaders_->Get("breath_orb"); progOrb != 0 && activeCoreMesh.Valid()) {
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                if (chassisIdx == 0) {
                    glEnable(GL_CULL_FACE);
                    glCullFace(GL_BACK);
                } else {
                    glDisable(GL_CULL_FACE);
                }
                glUseProgram(progOrb);

                // 2c. Main Sculpted Customizable 3D Geo-Core Chassis (smoothly spinning!)
                float spinAngle = static_cast<float>(lastSimTime_) * (chassisIdx == 0 ? 0.55f : 0.95f);
                glm::mat4 coreM = glm::translate(glm::mat4(1.0f), breathOrbPos_);
                coreM = glm::rotate(coreM, spinAngle, glm::vec3(0.0f, 1.0f, 0.0f));
                if (chassisIdx != 0) {
                    coreM = glm::rotate(coreM, 0.24f * std::sin(spinAngle * 0.7f), glm::vec3(1.0f, 0.0f, 0.35f));
                }
                coreM = glm::scale(coreM, glm::vec3(breathOrbRadius_));

                rhi::ObjectUBO obj{};
                obj.model = coreM;
                obj.baseColorRough = glm::vec4(primary, breathState_.fill);
                obj.emissiveMetal  = glm::vec4(secondary, static_cast<float>(static_cast<int>(breathState_.carried)));
                uboObject_.SubData(0, sizeof(obj), &obj);
                activeCoreMesh.Draw();
            }
            glDisable(GL_BLEND);
        });

    // Pass 8b2: Skyward Elemental Light Pillars over Awakened Totem Shrines (always visible, even in Tab Inspector!)
    graph_.AddPass(
        "P08b2_TotemLightBeams",
        [this]() { return !awakenedBeams_.empty() && lightBeamMesh_.Valid(); },
        [this](rhi::RenderBlackboard& /*bb*/) {
            GLuint progBeam = activeShaders_->Get("totem_beam");
            if (progBeam == 0) return;
            glBindFramebuffer(GL_FRAMEBUFFER, waterFbo_.Id());
            glViewport(0, 0, width_, height_);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_GREATER);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            glDisable(GL_CULL_FACE);
            glUseProgram(progBeam);
            for (const auto& b : awakenedBeams_) {
                rhi::ObjectUBO obj{};
                obj.model = glm::translate(glm::mat4(1.0f), b.pos);
                obj.baseColorRough = glm::vec4(b.color, 1.0f);
                uboObject_.SubData(0, sizeof(obj), &obj);
                lightBeamMesh_.Draw();
            }
            glEnable(GL_CULL_FACE);
            glDisable(GL_BLEND);
        });

    // Pass 8c: Half-Resolution Shadow-Aware Henyey-Greenstein Volumetric Sun Shafts
    graph_.AddPass(
        "P08c_Volumetric_Godrays",
        [this]() { return activeConfig_ && activeConfig_->enableVolumetrics && activeConfig_->enableCSM; },
        [this](rhi::RenderBlackboard& bb) {
            volumetric_.Execute(bb.GetTexture("GDepth"), bb.GetTexture("CSMArray"), *activeShaders_);
        });

    // Pass 9: Jorge Jimenez 6-Mip Physically Based Bloom Pyramid
    graph_.AddPass(
        "P09_Bloom_Jimenez6Mip",
        [this]() { return activeConfig_ && activeConfig_->enableBloom; },
        [this](rhi::RenderBlackboard& /*bb*/) {
            postFx_.ExecuteBloom(hdrColor_.Id(), fullscreenVao_.Id(), uboPostFx_, *activeShaders_);
        });

    // Pass 10: Bloom Composite + AgX Punchy Tone Mapping + All 15 Debug/Sim BufferViewer Modes
    graph_.AddPass(
        "P10_PostProcess_AgX",
        []() { return true; },
        [this](rhi::RenderBlackboard& bb) {
            GLuint prog = activeShaders_->Get("postprocess_agx");
            if (prog == 0) return;

            rhi::PostFxUBO postUbo{};
            postUbo.params = glm::vec4(
                activeConfig_->exposure,
                activeConfig_->enableAgX ? 1.0f : 0.0f,
                static_cast<float>(static_cast<int>(activeConfig_->debugView)),
                0.0f);
            postUbo.nearFarBloom = glm::vec4(
                activeCamera_->NearPlane(),
                activeCamera_->FarPlane(),
                activeConfig_->enableBloom ? 1.0f : 0.0f,
                activeConfig_->bloomMix);
            postUbo.cinematicFx = glm::vec4(
                activeConfig_->visorOpen,
                activeConfig_->visorGlitch,
                activeConfig_->lightningFlash,
                activeConfig_->lightningAzimuth);
            uboPostFx_.SubData(0, sizeof(postUbo), &postUbo);

            glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo_.Id());
            glViewport(0, 0, width_, height_);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            glDisable(GL_CULL_FACE);

            glBindTextureUnit(rhi::kTexHdrColor, bb.GetTexture("HDRColor"));
            glBindTextureUnit(rhi::kTexBloom, activeConfig_->enableBloom ? postFx_.BloomTextureId() : bb.FallbackBlack());
            glBindTextureUnit(rhi::kTexVolumetric, (activeConfig_->enableVolumetrics && activeConfig_->enableCSM) ? volumetric_.TextureId() : bb.FallbackBlack());
            glBindTextureUnit(rhi::kTexGAlbedo, bb.GetTexture("GAlbedo"));
            glBindTextureUnit(rhi::kTexGNormal, bb.GetTexture("GNormal"));
            glBindTextureUnit(rhi::kTexGDepth, bb.GetTexture("GDepth"));
            glBindTextureUnit(rhi::kTexGEntityId, bb.GetTexture("GEntityId"));
            glBindTextureUnit(rhi::kTexCsmArray, bb.GetTexture("CSMArray"));
            glBindTextureUnit(rhi::kTexBedrockH, fluidSim_.BedrockTextureId());
            glBindTextureUnit(rhi::kTexSandH, fluidSim_.SandTextureId());
            glBindTextureUnit(rhi::kTexObsidian, fluidSim_.ObsidianTextureId());
            glBindTextureUnit(rhi::kTexWaterH, fluidSim_.WaterTextureId());
            glBindTextureUnit(rhi::kTexWaterFlux, fluidSim_.WaterFluxTextureId());
            glBindTextureUnit(rhi::kTexWaterVel, fluidSim_.WaterVelTextureId());
            glBindTextureUnit(rhi::kTexLavaHT, fluidSim_.LavaTextureId());
            glBindTextureUnit(rhi::kTexVegFireWet, fluidSim_.VegFireWetTextureId());
            glBindTextureUnit(rhi::kTexGtao, activeConfig_->enableGTAO ? postFx_.GtaoTextureId() : bb.FallbackWhite());

            glUseProgram(prog);
            glBindVertexArray(fullscreenVao_.Id());
            glDrawArrays(GL_TRIANGLES, 0, 3);
        });
}

void SceneRenderer::RenderFrame(
    const Camera& camera,
    const RenderConfig& config,
    double simTime,
    rhi::ShaderManager& shaders,
    rhi::GpuProfiler& profiler) {
    activeCamera_ = &camera;
    activeConfig_ = &config;
    activeShaders_ = &shaders;

    if (config.enableCSM && config.csmResolution != csmResolution_) {
        AllocateCsmTarget(config.csmResolution);
    }

    UploadCameraAndLighting(camera, config, simTime);
    graph_.Execute(blackboard_, profiler);
    fluidSim_.PollAsyncMetrics();
    fluidSim_.DispatchAsyncMetrics(shaders);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

uint32_t SceneRenderer::PickEntityAtViewportPixel(int px, int py) const noexcept {
    if (!gbufferFbo_ || width_ <= 0 || height_ <= 0) return 0u;
    int clampedX = std::clamp(px, 0, width_ - 1);
    int glY = std::clamp(height_ - 1 - py, 0, height_ - 1);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, gbufferFbo_.Id());
    glReadBuffer(GL_COLOR_ATTACHMENT3);
    GLuint entityId = 0u;
    glReadPixels(clampedX, glY, 1, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, &entityId);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return entityId;
}

void SceneRenderer::BlitLdrToSwapchain(int swapWidth, int swapHeight) const noexcept {
    if (!ldrFbo_ || swapWidth <= 0 || swapHeight <= 0) return;
    glBlitNamedFramebuffer(
        ldrFbo_.Id(), 0,
        0, 0, width_, height_,
        0, 0, swapWidth, swapHeight,
        GL_COLOR_BUFFER_BIT, GL_LINEAR);
}

SceneEntity* SceneRenderer::FindEntityById(uint32_t id) noexcept {
    for (auto& e : entities_) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

} // namespace primordia::render
