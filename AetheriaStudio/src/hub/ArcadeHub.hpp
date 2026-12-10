#pragma once

#include "core/Config.hpp"
#include "editor/InspectorUI.hpp"
#include "story/StorySystem.hpp"

#include <string>

namespace primordia::hub {

struct ProfileStats {
    int primordiaStars = 0;
    int helioBestWave = 0;
    int helioBossesDefeated = 0;
    int helioHighScore = 0;
    int savedGraphicsQuality = -1; // -1 = auto-detect from GPU, 0=Low, 1=Medium, 2=High, 3=Ultra
    bool hasSavedAudio = false;
    bool savedAudioMuted = false;
    float savedMasterVolume = 0.72f;
    float savedMusicVolume = 0.55f;
};

struct HubActions {
    bool launchHelioclast = false;
    int helioArena = 0;
    bool helioSandbox = false;
    bool helioBossShowcase = false;
    bool helioAiArena = false;

    bool launchPrimordia = false;
    std::string primordiaLevel = "L01";
    bool primordiaSandbox = false;
    int primordiaSandboxArchetype = -1; // 0..3
    int primordiaAiIslandStyle = -1;    // 0..2
    bool primordiaCampaignMap = false;
    int primordiaDemoPreset = 0; // 9, 10, 11

    // Story Campaign, Cutscenes & 3D Hangar Customizer actions
    bool playStoryPrologue = false;
    bool continueStory = false;    // Smartly continues at exact next chapter (Act I L01-05 -> Act II Helioclast -> Act III L06-12 -> Epilogue)
    bool newStoryFromStart = false; // Resets story & campaign progress and starts fresh from Prologue -> L01
    int replayCutsceneId = -1;     // 0..4
    int setDecisionAct = 0;        // 1 or 2
    int setDecisionChoice = 0;     // 1 or 2
    bool customizationChanged = false;

    bool openInspector = false;
    bool openHelioInspector = false;
    bool quitApp = false;
    int previewExperience = -1; // 0 = Helioclast backdrop, 1 = Primordia backdrop
};

// AETHERIA STUDIO Command Console & Experience Hub:
//   - Renders over a live real-time 3D backdrop of the highlighted front
//   - 5 interactive tabs: War Room, Campaigns, Hangar 3D, Story Archive, Sandbox & Dev
//   - Live Two-Front War Effort telemetry, Cross-Front Perks, 3D Hangar Customizer & Cutscene Archive
class ArcadeHub {
public:
    void LoadProfile();
    void SaveProfile() const;

    ProfileStats& Profile() noexcept { return profile_; }
    const ProfileStats& Profile() const noexcept { return profile_; }

    int HighlightedExperience() const noexcept { return highlightedExp_; }
    void SetHighlightedExperience(int idx) noexcept { highlightedExp_ = idx; }

    int ActiveTab() const noexcept { return activeTab_; }
    void SetActiveTab(int tab) noexcept { activeTab_ = (tab < 0) ? 0 : (tab > 4 ? 4 : tab); }

    HubActions Draw(RenderConfig& config, const story::StoryState& storyState, const editor::UiFonts& fonts, int nextPrimSectorIdx = 0);

private:
    ProfileStats profile_{};
    int activeTab_ = 0;        // 0=War Room, 1=Campaigns, 2=Hangar 3D, 3=Story Archive, 4=Sandbox & Dev
    int highlightedExp_ = 1;   // 1=PRIMORDIA (Act I default), 0=HELIOCLAST (Act II)
    int selectedLogIdx_ = 0;
    bool archiveUnlockAll_ = false;
};

} // namespace primordia::hub
