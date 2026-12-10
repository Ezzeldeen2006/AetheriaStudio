#pragma once

#include "core/Camera.hpp"
#include "core/Config.hpp"
#include "core/TimeStep.hpp"
#include "editor/InspectorUI.hpp"
#include "game/BreathController.hpp"
#include "game/GameDirector.hpp"
#include "render/SceneRenderer.hpp"
#include "rhi/GpuProfiler.hpp"

#include <glm/glm.hpp>
#include <string>

namespace primordia::game {

struct HudActions {
    bool requestStartLevel = false;
    std::string levelId;
    bool requestStartSandbox = false;
    sim::IslandArchetype sandboxArchetype = sim::IslandArchetype::VolcanicCove;
    bool requestSandboxRegen = false;
    uint64_t sandboxNewSeed = 42;
    bool requestRestartLevel = false;
    bool requestNextLevel = false;
    bool requestMainMenu = false;
    bool requestTogglePause = false;
    bool requestToggleHelp = false;
    bool requestDismissTutorial = false;
    bool requestOpenInspector = false;
    bool requestQuit = false;
    bool requestToggleCampaignMap = false;
    int requestPowerSlot = -1;       // 0..4 ([1]..[5])
    int requestElementFilter = -1;   // 0=Auto, 1=Sand, 2=Water, 3=Lava, 4=Soil
    int requestDemoPreset = 0;       // 9=F9, 10=F10, 11=F11
    bool requestToggleSimPause = false;
    float requestTimeScale = -1.0f;
    bool requestCameraJump = false;
    glm::vec2 cameraJumpXZ{0.0f};
    int requestSandboxTsunamiEdge = -1; // 0..3
    bool requestSandboxEruptToggle = false;
    bool requestSandboxMeteorCenter = false;
    bool requestSandboxWildfire = false;
    bool requestSandboxReset = false;
    bool requestToggleMapView = false;
    int requestFocusKind = 0;        // 1=Volcano, 2=Tsunami Coast, 3=Active Hazard Village

    // New AAA UI/UX & Gameplay Actions:
    bool requestTriggerZealBlessing = false;
    int requestChannelPowerSlot = -1; // 0..4: spend 50 Devotion for +1 charge
    int requestRallyTotemIdx = -1;    // Click totem crest to rally Shamans
    bool requestToggleZenMode = false;
    bool requestToggleSettings = false;
    bool requestToggleRadial = false;
    float requestBrushRadiusDelta = 0.0f;
    bool requestResetCamera = false;
    int hoveredRadialWedge = -1;      // 0..4 powers, 5=Sand, 6=Water, 7=Zeal, 8=Auto
    bool requestCloseRadial = false;
    bool requestReturnToHub = false;
    bool requestShiftToAct2Helioclast = false;
    bool requestToggleAiOverlay = false;
    bool requestToggleScoutPov = false;
    int requestAiIslandStyle = -1; // 0=Balanced, 1=Volcanic, 2=Lagoon
};

struct HudViewState {
    bool showHud = true;
    bool showHelpModal = false;
    bool showCampaignMap = false;
    bool showQuickSettings = false;
    bool zenPhotoMode = false;
    bool tacticalMapView = false;
    int armedPowerSlot = -1;
    bool radialOpen = false;
    glm::vec2 radialCenter{0.0f};
    bool showAiOverlay = false;
    int aiIslandFitnessScore = 0;
    std::string aiIslandStyleName;
};

// PRIMORDIA AAA Diegetic & Primordial Obsidian-Gold UI/UX Layer:
//   - Custom ImDrawList sculpted basalt/bronze geometry & carved serif typography
//   - Frameless Cinematic Main Menu over live sunlit archipelago
//   - Connected 12-Island Archipelago Voyage Map
//   - Circular Bronze Astrolabe Minimap with live FOV wedge & degree ticks
//   - Slim Chronometer & Disaster Arc + Dramatic Disaster Scroll & Oracle Whispers
//   - Liquid-Fill Radial Breath Vessel, 5 Carved Power Medallions & Spirit Devotion Sun-Dial
//   - Fast-Flick 8-Wedge Radial Spirit Wheel [Shift], KAI Spirit Guide & [B] AI Vision Overlay
class GameHUD {
public:
    void ResetTransientState(bool clearMute = false) const noexcept {
        kaiMinimized_ = false;
        kaiPopupOpen_ = true;
        if (clearMute) kaiTipsMuted_ = false;
        kaiHasUnread_ = false;
        kaiLastSeenRev_ = 0;
        kaiPopupAge_ = 0.0f;
    }

    HudActions Draw(
        const GameDirector& director,
        const BreathController& breath,
        const render::SceneRenderer& renderer,
        const Camera& camera,
        RenderConfig& config,
        const TimeStep& timeStep,
        const rhi::GpuProfiler& profiler,
        const editor::UiFonts& fonts,
        const HudViewState& viewState = HudViewState{}) const;

private:
    void DrawWorldMarkers(
        const GameDirector& director,
        const BreathController& breath,
        const render::SceneRenderer& renderer,
        const Camera& camera,
        const RenderConfig& config,
        const editor::UiFonts& fonts,
        float simTime,
        HudActions& actions) const;

    void DrawHelpModal(float sw, float sh, const editor::UiFonts& fonts, HudActions& actions) const;
    void DrawCampaignMapModal(float sw, float sh, const GameDirector& director, const editor::UiFonts& fonts, HudActions& actions) const;
    void DrawLiveMinimap(float sw, const GameDirector& director, const render::SceneRenderer& renderer, const Camera& camera, const editor::UiFonts& fonts, float simTime, HudActions& actions) const;
    void DrawQuickSettingsPopover(float sw, float sh, RenderConfig& config, const editor::UiFonts& fonts, HudActions& actions) const;
    void DrawRadialWheel(float sw, float sh, const GameDirector& director, const BreathController& breath, const HudViewState& viewState, const editor::UiFonts& fonts, float simTime, HudActions& actions) const;

    mutable bool kaiMinimized_ = false;
    mutable bool kaiPopupOpen_ = true;
    mutable bool kaiTipsMuted_ = false;
    mutable bool kaiHasUnread_ = false;
    mutable uint64_t kaiLastSeenRev_ = 0;
    mutable float kaiPopupAge_ = 0.0f;
};

} // namespace primordia::game
