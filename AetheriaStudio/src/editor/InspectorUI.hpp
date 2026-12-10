#pragma once

#include "core/Camera.hpp"
#include "core/Config.hpp"
#include "core/TimeStep.hpp"
#include "helioclast/HelioclastRenderer.hpp"
#include "helioclast/HelioclastSim.hpp"
#include "render/SceneRenderer.hpp"
#include "rhi/GLContext.hpp"
#include "rhi/GpuProfiler.hpp"
#include "rhi/ShaderManager.hpp"

#include <cstdint>

struct ImFont;

namespace primordia::editor {

struct UiFonts {
    ImFont* body = nullptr;
    ImFont* small = nullptr;
    ImFont* heading = nullptr;
    ImFont* title = nullptr;
    ImFont* subtitle = nullptr;
    ImFont* mono = nullptr;
};

struct InspectorActions {
    bool requestRegenerateIsland = false;
    uint64_t newSeed = 42;
    bool requestReloadShaders = false;
    bool requestResetHeroView = false;
    bool requestResetWater = false;
    bool requestTsunamiWest = false;
    bool requestTsunamiSouth = false;
    bool requestHighlandFlood = false;
    bool requestLavaBurst = false;
    int desiredViewportWidth = 0;
    int desiredViewportHeight = 0;
    bool viewportHovered = false;
    bool gizmoUsing = false;
    bool gizmoOverOrUsing = false;
    bool requestExitInspector = false;
    bool requestReturnToHub = false;
    int requestHelioSwitchArena = -1;
    bool requestHelioBossShowcase = false;
};

class InspectorUI {
public:
    bool Initialize(GLFWwindow* window);
    void Shutdown();

    void BeginFrame();
    InspectorActions Draw(
        render::SceneRenderer& renderer,
        Camera& camera,
        RenderConfig& config,
        TimeStep& timeStep,
        const rhi::GLContext& glContext,
        const rhi::GpuProfiler& profiler,
        const rhi::ShaderManager& shaders,
        uint64_t currentSeed);
    InspectorActions DrawHelioclast(
        helioclast::HelioclastSim& sim,
        const helioclast::HelioclastRenderer& renderer,
        Camera& camera,
        RenderConfig& config,
        TimeStep& timeStep,
        const rhi::GLContext& glContext,
        const rhi::GpuProfiler& profiler,
        const rhi::ShaderManager& shaders);
    void EndFrame();

    bool WantsKeyboard() const noexcept;
    bool WantsMouse() const noexcept;
    uint32_t SelectedEntityId() const noexcept { return selectedEntityId_; }
    void SetSelectedEntityId(uint32_t id) noexcept { selectedEntityId_ = id; }
    const UiFonts& Fonts() const noexcept { return fonts_; }

private:
    void ApplyTheme();

    bool initialized_ = false;
    UiFonts fonts_{};
    uint32_t selectedEntityId_ = 10u; // Default select Ancient Totem
    int gizmoOperation_ = 0;          // 0=Translate, 1=Rotate, 2=Scale
    int seedInput_ = 42;
    uint64_t lastSyncedSeed_ = UINT64_MAX;
    bool gizmoLockWindowMove_ = false;
    float lastLayoutW_ = 0.0f;
    float lastLayoutH_ = 0.0f;
};

} // namespace primordia::editor
