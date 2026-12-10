#pragma once

#include "audio/AudioEngine.hpp"
#include "core/Camera.hpp"
#include "core/Config.hpp"
#include "core/TimeStep.hpp"
#include "editor/InspectorUI.hpp"
#include "game/BreathController.hpp"
#include "game/GameDirector.hpp"
#include "game/GameHUD.hpp"
#include "harness/CommandLine.hpp"
#include "harness/ReplayRecorder.hpp"
#include "harness/ScriptRunner.hpp"
#include "helioclast/HelioclastHUD.hpp"
#include "helioclast/HelioclastRenderer.hpp"
#include "helioclast/HelioclastSim.hpp"
#include "hub/ArcadeHub.hpp"
#include "render/SceneRenderer.hpp"
#include "rhi/GLContext.hpp"
#include "rhi/GpuProfiler.hpp"
#include "rhi/ShaderManager.hpp"
#include "sim/IslandAI.hpp"
#include "story/CutsceneUI.hpp"
#include "story/StorySystem.hpp"

#include <string>
#include <vector>

namespace primordia {

enum class ActiveExperience : uint8_t {
    Hub        = 0,
    Primordia  = 1,
    Helioclast = 2
};

class App {
public:
    int Run(const harness::CliOptions& cli);

private:
    void ShutdownAll();
    void ApplyOverrideKeyValue(const std::string& k, const std::string& v);
    void ApplyCliOverrides(const harness::CliOptions& cli);
    void ClearInteractiveDragState() noexcept;
    void LoadLevelAndRebuild(const std::string& levelId, bool useCliSeed = false, uint64_t overrideSeed = 42);
    void StartSandboxAndRebuild(sim::IslandArchetype archetype, uint64_t seed);
    void StartAIIslandAndRebuild(sim::IslandAIStyle style);
    void ActivateDemoPreset(int presetNum);
    void ResetTransientSessionState();
    void FlushProfileStats(bool saveToDisk);
    void ResetHeroCamera(bool resetSun = false);
    void FocusCameraOnLevelStart();
    void ToggleTacticalMapView();
    void ToggleScoutPov();
    void TriggerVisorAwakening(const char* theaterLabel, bool isHeadless);
    void StartPrimordiaIntroCinematic(bool isHeadless, bool forceDemo = false, bool briskPostPrologue = false);
    void StartHelioBossCinematic(const glm::vec2& bossPosXZ, bool isHeadless, bool forceDemo = false);
    void EndInGameCinematic(bool restoreCamera = true);
    void StepInGameCinematic(float dt);
    void BeginStoryCutscene(int cutsceneId, int postAction = 0, bool isArchiveReplay = false);
    void PrepareLiveCutsceneShot(int shotId, story::CutsceneStage stage);
    void RenderLiveStoryCutscene(float cdt, int fbW, int fbH, bool isHeadless, story::CutsceneActions& outAct);
    void FinishStoryCutscene(const story::CutsceneActions& cutAct, bool isHeadless);
    story::CutsceneAudioState BuildCutsceneAudioState() const noexcept;
    void LaunchPrimordiaSector(const std::string& levelId, bool isHeadless, bool briskPostPrologue = false);
    void LaunchHelioclastSession(int arena, bool sandbox, bool bossShowcase, bool aiArena, bool isHeadless, bool playOrbitalIntroIfUnseen = true);
    void ApplyPrimordiaStoryPerks(bool isHeadless);
    void ApplyHelioclastStoryPerks(bool isHeadless);
    void StepCinematicAtmosphere(float dt, bool isHeadless);
    void MaybeCaptureSequenceFrame(const harness::CliOptions& cli, int fbW, int fbH, bool captureBackbuffer, std::vector<std::string>& outShots);
    void ProcessInteractiveInput(double dt, bool allowViewportControl);
    void ProcessHelioclastInput(double dt, bool allowViewportControl);
    bool ComputeHelioMouseRay(double mx, double my, glm::vec3& outRo, glm::vec3& outRd) const;
    bool RaycastHelioDeck(double mx, double my, glm::vec2& outXZ) const;
    bool RaycastHelioPlaneY(double mx, double my, float planeY, glm::vec2& outXZ) const;
    void ExecuteScriptCommands(const std::vector<harness::ScriptCommand>& cmds, const harness::CliOptions& cli, std::vector<std::string>& outShots);
    static DebugViewMode ParseDebugView(const std::string& name);

    static void ScrollCallback(GLFWwindow* window, double xoffset, double yoffset);
    static void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);

    rhi::GLContext glContext_;
    rhi::ShaderManager shaders_;
    rhi::GpuProfiler profiler_;
    render::SceneRenderer renderer_;
    editor::InspectorUI inspector_;
    audio::AudioEngine audio_;
    game::BreathController breath_;
    game::GameDirector director_;
    game::GameHUD hud_;
    harness::ReplayRecorder recorder_;

    Camera camera_;
    Camera helioCamera_;
    Camera cutsceneCamera_;
    RenderConfig renderConfig_;
    TimeStep timeStep_;

    ActiveExperience activeExp_ = ActiveExperience::Primordia;
    helioclast::HelioclastSim helioSim_;
    helioclast::HelioclastSim cutsceneHelioSim_;
    helioclast::HelioclastSim hubPreviewHelioSim_;
    helioclast::HelioclastRenderer helioRenderer_;
    helioclast::HelioclastHUD helioHud_;
    hub::ArcadeHub arcadeHub_;
    story::StoryManager story_;
    story::CutsceneUI cutsceneUi_;
    struct CineBeat {
        float duration = 2.6f;
        glm::vec3 startTarget{0.0f};
        glm::vec3 endTarget{0.0f};
        float startDist = 120.0f, endDist = 140.0f;
        float startYaw = 0.0f, endYaw = 0.0f;
        float startPitch = 16.0f, endPitch = 22.0f;
        story::Speaker speaker = story::Speaker::KAI0;
        std::string speakerTag;
        std::string subtitle;
        std::string voiceWav;
        bool isHostile = false;
    };
    struct InGameCinematic {
        bool active = false;
        int kind = 0; // 1 = Primordia Multi-Beat Arrival, 2 = Helioclast Sovereign Boss Entrance
        float elapsed = 0.0f;
        float duration = 14.8f;
        int activeBeat = 0;
        float beatElapsed = 0.0f;
        bool startedPlayback = false;
        bool beatLeadFxFired = false;
        bool beatVoiceStarted = false;
        bool beatVoiceSawActive = false;
        float beatPostVoiceHold = 0.0f;
        std::vector<CineBeat> beats;
        glm::vec3 returnTarget{0.0f};
        float returnDist = 124.0f;
        float returnYaw = 28.0f;
        float returnPitch = 44.0f;
        glm::vec3 kaiHeroPos{0.0f, 34.0f, 0.0f};
        story::Speaker speaker = story::Speaker::KAI0;
        std::string speakerTag;
        std::string subtitle;
        bool isHostile = false;
    };

    bool isHeadless_ = false;
    int cliCineDemo_ = 0; // 0=off, 1=Primordia 3D flyover demo, 2=Helioclast 3D boss demo
    int lastVoicedCutsceneId_ = -1;
    int lastVoicedSlideIdx_ = -1;
    int cutscenePreparedShotId_ = -1;
    RenderConfig cutsceneSavedCfg_{};
    bool cutsceneSavedCfgValid_ = false;
    bool helioSessionDirty_ = false;
    float aegisVoiceCooldown_ = 0.0f;
    bool aegisFirstStrikeVoiced_ = false;
    InGameCinematic inGameCine_{};
    bool visorActive_ = false;
    float visorTimer_ = 0.0f;
    std::string visorTheaterLabel_ = "VERIDIA SURFACE FRONT";
    float lightningCooldown_ = 5.5f;
    float lightningPhase_ = 0.0f;
    bool cliVisorOverride_ = false;
    bool cliLightningOverride_ = false;
    bool scoutPovActive_ = false;
    glm::vec3 savedCamTarget_{0.0f, 10.0f, 0.0f};
    float savedCamDist_ = 165.0f;
    float savedCamYaw_ = 22.0f;
    float savedCamPitch_ = 24.0f;
    int pendingPostCutsceneAction_ = 0; // 0=none, 1=Prim L01, 2=Act II Chain(Cut2->Helio), 3=Helio Deploy, 4=Helio Boss Flyover, 5=Prim L06 Intro
    bool hangPreviewWasPrim_ = false;
    uint64_t seqFrameCounter_ = 0;
    float scriptOrbitYaw_ = 0.0f;
    float scriptOrbitPitch_ = 0.0f;
    float scriptOrbitDist_ = 0.0f;
    int helioLastCommWave_ = 0;
    bool helioBossCommSent_ = false;
    bool helioBossCinePlayedForWave_ = false;
    int helioPlacementKind_ = -1;
    float helioPlacementYaw_ = 0.35f;
    glm::vec2 helioHoverXZ_{0.0f};
    bool helioHoverValid_ = false;
    int helioDraggingConstructId_ = -1;
    bool helioDraggingAim_ = false;
    bool helioDragExceededDeadzone_ = false;
    double helioDragStartX_ = 0.0;
    double helioDragStartY_ = 0.0;
    bool helioLmbWasDown_ = false;
    bool helioRmbCancelActive_ = false;
    int helioRecordedBosses_ = 0;
    bool helioPendingFlare_ = false;
    bool helioPendingNova_ = false;
    bool helioPendingOrbital_ = false;
    bool helioPendingOrbitalFromHud_ = false;
    bool helioPendingStartWave_ = false;
    bool helioPendingDelete_ = false;
    int helioPendingQuickKey_ = -1; // 0..5 for [1..6] in Helioclast mode
    bool showAiOverlay_ = false;
    uint32_t aiArenaCounter_ = 1;
    sim::IslandFitnessReport lastIslandFitness_{};

    uint64_t currentSeed_ = 42;
    double pendingScroll_ = 0.0;
    bool orbiting_ = false;
    bool rmbWasDown_ = false;
    bool rmbStartedEmpty_ = false;
    bool wantInhale_ = false;
    bool wantExhale_ = false;
    bool leftShiftWasDown_ = false;
    bool suppressMouseUntilRelease_ = false;
    std::vector<float> naturePodCooldowns_;
    bool showGameHud_ = true;
    bool showHelpModal_ = false;
    bool showCampaignMap_ = false;
    bool showQuickSettings_ = false;
    bool zenPhotoMode_ = false;
    bool radialWheelOpen_ = false;
    bool radialToggleSticky_ = false;
    bool radialUsedScroll_ = false;
    glm::vec2 radialCenter_{640.0f, 360.0f};
    int lastHoveredRadialWedge_ = -1;
    int pendingBlessing_ = 0;
    double lastMouseX_ = 0.0;
    double lastMouseY_ = 0.0;
    bool requestReloadShaders_ = false;
    bool requestResetHero_ = false;
    bool requestTsunamiKey_ = false;
    bool requestFloodKey_ = false;
    int pendingPowerSlot_ = -1;
    int armedPowerSlot_ = -1;
    int pendingDemoPreset_ = 0;
    bool tacticalMapView_ = false;
    double hotReloadPollTimer_ = 0.0;
};

} // namespace primordia
