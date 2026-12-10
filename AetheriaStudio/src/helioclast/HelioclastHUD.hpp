#pragma once

#include "core/Camera.hpp"
#include "core/Config.hpp"
#include "core/TimeStep.hpp"
#include "editor/InspectorUI.hpp"
#include "helioclast/HelioclastSim.hpp"

namespace primordia::helioclast {

struct HelioHudActions {
    int selectPlacementKind = -1; // 0..5, or -2 to cancel
    int upgradePath = -1;         // 0..2 for selected construct
    bool cycleTargetMode = false;
    bool sellSelected = false;
    float rotateSelectedDelta = 0.0f;
    float setSelectedYawDeg = -9999.0f;
    float setSunAngleDeg = -9999.0f;
    bool triggerSolarFlare = false;
    bool triggerChromaticNova = false;
    bool triggerOrbitalStrike = false;
    bool triggerOrbitalStrikeFromHud = false;
    bool returnToAct3 = false;
    bool startNextWave = false;
    bool toggleAutoStart = false;
    bool spawnBoss = false;
    bool clearArena = false;
    int switchArena = -1;
    bool toggleSimPause = false;
    float setTimeScale = -1.0f;
    bool togglePauseModal = false;
    bool restartGame = false;
    bool returnToHub = false;
    bool openInspector = false;
    bool toggleAiOverlay = false;
    bool generateAiArena = false;
    bool toggleHelpModal = false;
    bool continueEndless = false;
    bool toggleScoutPov = false;
    int pickRelicIdx = -1;
};

class HelioclastHUD {
public:
    void ResetTransientState(bool clearMute = false) const noexcept {
        showAudioPopover_ = false;
        luxPopupOpen_ = true;
        if (clearMute) luxTipsMuted_ = false;
        luxLastSeenRev_ = 0;
        luxPopupAge_ = 0.0f;
        relicRevealAge_ = 0.0f;
        relicWasOpen_ = false;
        lastLumens_ = -1;
        lumenDelta_ = 0;
        lumenDeltaTimer_ = 0.0f;
    }

    bool IsAudioPopoverOpen() const noexcept { return showAudioPopover_; }

    bool CloseAudioPopover() const noexcept {
        if (showAudioPopover_) {
            showAudioPopover_ = false;
            return true;
        }
        return false;
    }

    HelioHudActions Draw(
        const HelioclastSim& sim,
        const Camera& camera,
        RenderConfig& config,
        const TimeStep& timeStep,
        const editor::UiFonts& fonts,
        int activePlacementKind,
        bool showAiOverlay,
        PlacementStatus ghostStatus = PlacementStatus::Valid,
        glm::vec2 ghostPosXZ = glm::vec2(0.0f),
        bool ghostHovered = false,
        bool showHelpModal = false,
        bool showHud = true,
        bool canAdvanceToAct3 = false) const;

private:
    mutable bool showAudioPopover_ = false;
    mutable bool luxPopupOpen_ = true;
    mutable bool luxTipsMuted_ = false;
    mutable uint64_t luxLastSeenRev_ = 0;
    mutable float luxPopupAge_ = 0.0f;
    mutable float relicRevealAge_ = 0.0f;
    mutable bool relicWasOpen_ = false;
    mutable int lastLumens_ = -1;
    mutable int lumenDelta_ = 0;
    mutable float lumenDeltaTimer_ = 0.0f;
};

} // namespace primordia::helioclast
