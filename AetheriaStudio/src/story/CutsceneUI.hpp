#pragma once

#include "editor/InspectorUI.hpp"
#include "rhi/GLHandles.hpp"
#include "story/StorySystem.hpp"

#include <array>

namespace primordia::story {

struct CutsceneActions {
    bool finished = false;
    bool skipped = false;
    int decisionAct = 0;    // 1 or 2 if player clicked a Command Decision
    int decisionChoice = 0; // 1 or 2
};

// OpenGL texture-backed Illustrated Cutscene Player, Animated Holo-Comms Feed,
// and Visor Awakening Boot-Up HUD Overlay.
class CutsceneUI {
public:
    void Initialize();
    void Shutdown();

    void StartCutscene(int cutsceneId);
    void CloseCutscene(bool asSkip = false) noexcept;
    bool IsCutsceneOpen() const noexcept { return active_; }
    int CurrentCutsceneId() const noexcept { return cutsceneId_; }
    int CurrentSlideIdx() const noexcept { return slideIdx_; }
    bool IsShowingDecision() const noexcept { return showingDecision_; }

    // Advance slide on keyboard Space/Enter or finish cleanly via pending latch
    void AdvanceOrFinish();
    CutsceneActions ConsumePendingActions() noexcept;

    CutsceneActions DrawCutscene(float dt, const editor::UiFonts& fonts, const StoryState& state);
    void DrawHoloComms(const HoloCommMsg* msg, float simTime, const editor::UiFonts& fonts, float topY, bool& outDismissed) const;
    void DrawVisorBootOverlay(float visorOpen, const char* theaterLabel, float simTime, const editor::UiFonts& fonts) const;
    void DrawInGameCinematicOverlay(
        float progress,
        float beatElapsed,
        int beatIdx,
        int beatCount,
        Speaker speaker,
        const char* speakerTag,
        const char* subtitle,
        bool isHostile,
        float simTime,
        const editor::UiFonts& fonts,
        bool voiceActive = true) const;

    GLuint PanelTextureId(int idx) const noexcept {
        return (idx >= 0 && idx < 6) ? panelTex_[static_cast<size_t>(idx)].Id() : 0u;
    }

private:
    std::array<rhi::Texture, 6> panelTex_;
    bool active_ = false;
    int cutsceneId_ = 0;
    int slideIdx_ = 0;
    float slideTime_ = 0.0f;
    bool showingDecision_ = false;
    bool pendingFinished_ = false;
    bool pendingSkipped_ = false;
};

} // namespace primordia::story
