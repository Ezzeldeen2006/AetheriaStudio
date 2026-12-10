#pragma once

#include "core/Config.hpp"
#include "game/LevelLoader.hpp"
#include "game/Objectives.hpp"
#include "game/VillagerSystem.hpp"
#include "rhi/GpuTypes.hpp"
#include "sim/IslandGenerator.hpp"

#include <array>
#include <string>
#include <vector>

namespace primordia::game {

enum class GameMode : uint8_t {
    MainMenu = 0,
    Playing  = 1,
    Paused   = 2,
    Victory  = 3,
    Defeat   = 4
};

struct PendingPowerDispatch {
    int powerId = 0; // 3=Petrify, 4=Rainstorm, 5=Uplift, 6=StillWater, 7=IgniteWildfire
    float worldX = 0.0f;
    float worldZ = 0.0f;
    float radius = 24.0f;
};

struct WorldCallout {
    glm::vec3 worldPos{0.0f};
    std::string text;
    glm::vec3 color{1.0f, 0.85f, 0.45f};
    float age = 0.0f;
    float lifetime = 2.6f;
};

struct OracleWhisper {
    std::string text;
    int kind = 0; // 0=gold/info, 1=danger/lava, 2=water/tsunami, 3=blessing/emerald
    float age = 0.0f;
    float lifetime = 5.5f;
};

struct TutorialProgress {
    bool movedCamera = false;
    bool inhaledElement = false;
    bool exhaledElement = false;
    bool castPower = false;
    bool dismissed = false;
    bool guidedActive = false;
    int guidedStep = 0; // 0=GatherSand, 1=PourBridge, 2=AwakenTotem, 3=TameEruption, 4=JellifyTsunami, 5=Done

    bool AllDone() const noexcept {
        return guidedStep >= 5 || (movedCamera && inhaledElement && exhaledElement && castPower);
    }
};

struct DirectorTickOutput {
    bool triggerTsunami = false;
    int tsunamiEdge = 3;
    float tsunamiHeight = 8.5f;
    std::vector<PendingPowerDispatch> powers;
    bool levelJustWon = false;
    bool levelJustLost = false;
    bool powerJustActivated = false;
    bool totemJustAwakened = false;
    bool impactTrauma = false;
    int disasterTriggeredKind = -1; // 0=Eruption, 1=Tsunami, 2=Wildfire, 3=Rain
    std::string disasterTriggeredLabel;
    int disasterTelegraphKind = -1; // 0=Eruption, 1=Tsunami, 2=Wildfire, 3=Rain (fired 6s BEFORE impact!)
    int disasterTelegraphEdge = 3;
    std::string disasterTelegraphLabel;
};

// Orchestrates active level state, scheduled disaster timeline, 5 Totem Power charges,
// living Villager/Shaman rituals, multi-village HP, Sandbox mode, and star tracking.
class GameDirector {
public:
    void Initialize(bool startInMenu, bool persistProgress = true);

    void StartLevel(const std::string& levelId, RenderConfig& renderCfg);
    void StartLevelByIndex(size_t idx, RenderConfig& renderCfg);
    void StartSandbox(sim::IslandArchetype archetype, uint64_t seed, RenderConfig& renderCfg);
    void StartTimedEruption(float rate, float durationSec, RenderConfig& renderCfg) noexcept {
        activeEruptionRate_ = rate;
        eruptionTimer_ = std::max(eruptionTimer_, durationSec);
        renderCfg.eruptionRate = rate;
    }
    void RestartCurrentLevel(RenderConfig& renderCfg);
    void ReturnToMenu() noexcept { mode_ = GameMode::MainMenu; sandboxMode_ = false; }
    void TogglePause() noexcept;

    void OnIslandRebuilt(const sim::IslandHeightfield& hf, RenderConfig& renderCfg);

    // Player or scripted activation of Totem Powers: 0=Petrify[1], 1=Rain[2], 2=Uplift[3], 3=Still[4], 4=Meteor[5]
    bool TriggerTotemPower(int slot, float worldX, float worldZ, RenderConfig& renderCfg);

    DirectorTickOutput StepTick(
        float dt,
        RenderConfig& renderCfg,
        const sim::IslandHeightfield& hf,
        const rhi::SimProbesGPU& probes,
        uint32_t vegCells,
        bool allowWinLose = true,
        uint32_t obsidianCells = 0u,
        bool metricsValid = true);

    GameMode Mode() const noexcept { return mode_; }
    void SetMode(GameMode m) noexcept { mode_ = m; }

    const std::vector<LevelSpec>& AllLevels() const noexcept { return levels_; }
    const LevelSpec& ActiveLevel() const noexcept { return activeLevel_; }
    size_t ActiveLevelIndex() const noexcept { return activeLevelIdx_; }
    const ObjectiveStatus& Objectives() const noexcept { return obj_; }

    int PowerCharges(int slot) const noexcept {
        if (sandboxMode_) return 99;
        return (slot >= 0 && slot < 5) ? powerCharges_[slot] : 0;
    }
    void GrantBonusPowerCharge(int slot, int count = 1) noexcept {
        if (slot >= 0 && slot < 5 && count > 0) powerCharges_[slot] += count;
    }
    void SetCampaignModifiers(float jellifyDurScale, float repairScale) noexcept {
        jellifyDurationScale_ = jellifyDurScale;
        repairRateScale_ = repairScale;
    }
    float JellifyDurationSec() const noexcept { return 12.0f * jellifyDurationScale_; }
    int EarnedStarsForLevel(size_t idx) const noexcept { return (idx < bestStars_.size()) ? bestStars_[idx] : 0; }
    int TotalEarnedStars() const noexcept;
    bool IsSandbox() const noexcept { return sandboxMode_; }
    int EngineeringFeats() const noexcept { return engineeringFeats_; }
    const std::string& BannerMessage() const noexcept { return bannerMsg_; }
    float BannerTimer() const noexcept { return bannerTimer_; }
    const std::vector<glm::vec2>& SafePathXZ() const noexcept { return safePathXZ_; }
    const VillagerSystem& Villagers() const noexcept { return villagers_; }
    const std::vector<float>& VillageHps() const noexcept { return villageHps_; }
    const std::vector<bool>& VillageSafes() const noexcept { return villageSafes_; }

    TutorialProgress& Tutorial() noexcept { return tutorial_; }
    const TutorialProgress& Tutorial() const noexcept { return tutorial_; }

    void SaveProgress() const;
    void LoadProgress();
    void ResetProgress() {
        bestStars_.assign(levels_.size(), 0);
        SaveProgress();
    }
    int NextUnclearedLevelIndex() const noexcept {
        for (size_t i = 0; i < bestStars_.size(); ++i) {
            if (bestStars_[i] <= 0) return static_cast<int>(i);
        }
        return static_cast<int>(bestStars_.size());
    }

    // Returns pointer to next untriggered disaster event, or nullptr if all have fired
    const DisasterEvent* NextUpcomingDisaster() const noexcept;

    // Divine Devotion, Tribal Zeal Blessing, Power Channeling, Shaman Rally, World Callouts & Oracle Whispers
    float Devotion() const noexcept { return sandboxMode_ ? 100.0f : devotion_; }
    float ShamanZealTimer() const noexcept { return villagers_.ZealTimer(); }
    int PriorityTotemIndex() const noexcept { return villagers_.PriorityTotem(); }
    const std::vector<WorldCallout>& Callouts() const noexcept { return callouts_; }
    const std::vector<OracleWhisper>& Whispers() const noexcept { return whispers_; }
    void PushCallout(const glm::vec3& pos, const std::string& text, const glm::vec3& col, float life = 2.6f);
    void PushWhisper(const std::string& text, int kind = 0, float life = 5.5f);
    bool TriggerTribalZealBlessing(const sim::IslandHeightfield& hf);
    bool ChannelDevotionForPower(int slot, const sim::IslandHeightfield& hf);
    void RallyShamansToTotem(int totemIdx);

    // Cute Spirit Companion KAI dialogue
    const std::string& KaiMessage() const noexcept { return kaiMessage_; }
    int KaiMood() const noexcept { return kaiMood_; } // 0=Happy, 1=Guide, 2=Alert, 3=Excited
    uint64_t KaiMessageRevision() const noexcept { return kaiRevision_; }
    void SetKai(const std::string& msg, int mood) {
        if (msg != kaiMessage_ || mood != kaiMood_) {
            kaiMessage_ = msg;
            kaiMood_ = mood;
            ++kaiRevision_;
        }
    }

private:
    std::vector<LevelSpec> levels_;
    std::vector<int> bestStars_;
    LevelSpec activeLevel_;
    size_t activeLevelIdx_ = 0;

    GameMode mode_ = GameMode::Playing;
    bool sandboxMode_ = false;
    bool persistProgress_ = true;
    bool initialLinkChecked_ = false;
    ObjectiveStatus obj_{};
    TutorialProgress tutorial_{};
    std::array<int, 5> powerCharges_{2, 2, 2, 1, 1};
    std::vector<PendingPowerDispatch> queuedPowers_;
    VillagerSystem villagers_;
    std::vector<float> villageHps_{100.0f};
    std::vector<bool> villageSafes_{true};
    std::vector<bool> bridgeFeatAwarded_;
    float kaiAlertCooldown_ = 0.0f;
    float jellifyDurationScale_ = 1.0f;
    float repairRateScale_ = 1.0f;

    float eruptionTimer_ = 0.0f;
    float activeEruptionRate_ = 0.0f;
    float rainTimer_ = 0.0f;
    std::string bannerMsg_;
    float bannerTimer_ = 0.0f;
    bool totemBonusAwarded_ = false;
    int engineeringFeats_ = 0;
    uint32_t baselineObsidianCells_ = 0;
    bool baselineObsidianCaptured_ = false;
    uint32_t lastObsidianMilestone_ = 0;
    std::vector<glm::vec2> safePathXZ_;

    float devotion_ = 35.0f;
    std::string kaiMessage_ = "Unit KAI-0 online! Hold LMB to scoop Sand or Water, and RMB to pour walls!";
    int kaiMood_ = 1;
    uint64_t kaiRevision_ = 1;
    std::vector<WorldCallout> callouts_;
    std::vector<OracleWhisper> whispers_;
};

} // namespace primordia::game
