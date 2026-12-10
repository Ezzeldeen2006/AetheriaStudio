#pragma once

#include "editor/InspectorUI.hpp"
#include "story/StorySystem.hpp"

namespace primordia::story {

struct CutsceneActions {
    bool finished = false;
    bool skipped = false;
    int decisionAct = 0;    // 1 or 2 if player clicked a Command Decision
    int decisionChoice = 0; // 1 or 2
};

struct CutsceneAudioState {
    bool audioEnabled = false;     // true when real AudioEngine playback is active
    bool voicePlaying = false;     // true while WAV narration is actively speaking
    float voiceLevel = 0.0f;       // [0..1] live RMS envelope driving waveform bars
    float voiceProgress = 0.0f;    // [0..1] playback progress of active WAV narration
    float voiceDurationSec = 0.0f; // total duration (s) of active WAV narration
};

// Real-Time 3D Motion Cutscene HUD Overlay (widescreen letterbox, minimal sci-fi comms
// bar with live audio waveform, audio-synced high-contrast subtitles, and branching
// Act Command Decisions), plus Animated Holo-Comms Feed and Visor Boot-Up HUD Overlay.
class CutsceneUI {
public:
    void Initialize() noexcept {}
    void Shutdown() noexcept { active_ = false; }

    void StartCutscene(int cutsceneId, bool isArchiveReplay = false);
    void CloseCutscene(bool asSkip = false) noexcept;

    bool IsCutsceneOpen() const noexcept { return active_; }
    bool IsArchiveReplay() const noexcept { return isArchiveReplay_; }
    int CurrentCutsceneId() const noexcept { return cutsceneId_; }
    int CurrentSlideIdx() const noexcept { return slideIdx_; }
    bool IsShowingDecision() const noexcept { return showingDecision_; }
    float SlideElapsed() const noexcept { return slideTime_; }
    float TotalElapsed() const noexcept { return totalTime_; }
    bool VoiceTriggeredForSlide() const noexcept { return slideVoiceStarted_; }
    void MarkSlideVoiceStarted() noexcept { slideVoiceStarted_ = true; }

    // Advance slide on keyboard Space/Enter or finish cleanly via pending latch
    void AdvanceOrFinish();
    CutsceneActions ConsumePendingActions() noexcept;

    CutsceneActions DrawCutscene(
        float dt,
        const editor::UiFonts& fonts,
        const StoryState& state,
        const CutsceneAudioState& audioState);

    void DrawHoloComms(
        const HoloCommMsg* msg,
        float simTime,
        const editor::UiFonts& fonts,
        float topY,
        bool& outDismissed,
        float voiceLevel = 0.0f) const;

    void DrawVisorBootOverlay(
        float visorOpen,
        const char* theaterLabel,
        float simTime,
        const editor::UiFonts& fonts) const;

    bool DrawInGameCinematicOverlay(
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
        const CutsceneAudioState& audioState) const;

private:
    bool active_ = false;
    bool isArchiveReplay_ = false;
    int cutsceneId_ = 0;
    int slideIdx_ = 0;
    float slideTime_ = 0.0f;
    float totalTime_ = 0.0f;
    float postVoiceHold_ = 0.0f;
    bool slideVoiceStarted_ = false;
    bool slideVoiceSawActive_ = false;
    bool revealFullText_ = false;
    bool showingDecision_ = false;
    bool pendingFinished_ = false;
    bool pendingSkipped_ = false;
};

} // namespace primordia::story
