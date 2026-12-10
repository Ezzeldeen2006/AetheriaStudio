#pragma once

#include "rhi/GpuTypes.hpp"
#include "sim/IslandGenerator.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace primordia::game {

enum class AgentRole : uint8_t {
    Settler      = 0,
    Shaman       = 1,
    Canoe        = 2,
    Seabird      = 3,
    TotemCrystal = 4
};

enum class UtilityAction : uint8_t {
    Idle          = 0,
    Gather        = 1,
    TotemRitual   = 2,
    FleeDanger    = 3,
    RepairVillage = 4,
    Celebrate     = 5
};

inline const char* UtilityActionName(UtilityAction a) noexcept {
    switch (a) {
        case UtilityAction::Gather:        return "GATHER";
        case UtilityAction::TotemRitual:   return "RITUAL";
        case UtilityAction::FleeDanger:    return "FLEE";
        case UtilityAction::RepairVillage: return "REPAIR";
        case UtilityAction::Celebrate:     return "CELEBRATE";
        default:                           return "IDLE";
    }
}

struct TotemRuntimeState {
    int powerSlot = 0;
    glm::vec3 pos{0.0f};
    glm::vec3 color{0.25f, 0.85f, 1.0f};
    std::string name;
    bool pathLinked = false;
    bool awakened = false;
    float ritualProgress = 0.0f; // 0..1 while shamans dance at shrine
    float buildProgress = 0.0f;  // 0..1 animated new village huts rising from the earth!
    float rechargeTimer = 0.0f;
    int linkedVillageIdx = 0;
    glm::vec2 blockedGapXZ{0.0f};
    bool hasBlockedGap = false;
    std::vector<glm::vec2> bfsPathXZ;
};

struct LivingAgent {
    AgentRole role = AgentRole::Settler;
    glm::vec3 pos{0.0f};
    float yawRad = 0.0f;
    float scale = 1.0f;
    float phase = 0.0f;
    int animState = 0;           // 0=idle, 1=walk, 2=dance, 3=panic, 4=canoe, 5=bird, 6=crystal
    float torchGlow = 0.0f;
    glm::vec3 tint{1.0f};
    float bankRad = 0.0f;

    int homeVillageIdx = 0;
    int targetTotemIdx = -1;
    glm::vec2 wanderTargetXZ{0.0f};
    float waitTimer = 0.0f;
    float strandedTimer = 0.0f;
    float pathCursor = 0.0f;     // progress along Totem bfsPathXZ [0..N-1]
    int ritualSlot = 0;          // 0..4 around Totem circle

    // Autonomous Utility AI decision state
    UtilityAction aiAction = UtilityAction::Idle;
    float aiScore = 0.0f;
};

struct VillagerTickResult {
    std::vector<int> newlyAwakenedTotemPowers; // powerSlots awakened this tick
    std::vector<glm::vec3> newlyAwakenedPositions; // world positions for oasis vegetation bloom
    std::vector<int> rechargedTotemPowers;     // periodic shrine recharge bonus
    std::vector<float> villageRepairHp;        // safe-only village repair delta from Utility AI
    bool passageJustOpened = false;
};

struct AgentDrawRanges {
    uint32_t villagerOffset = 0, villagerCount = 0;
    uint32_t canoeOffset    = 0, canoeCount    = 0;
    uint32_t birdOffset     = 0, birdCount     = 0;
    uint32_t crystalOffset  = 0, crystalCount  = 0;
};

// Simulates living From Dust-style Tribal Settlers, Torch-Bearing Shaman Expeditions,
// Outrigger Canoes, Tropical Seabirds, and Spinning Levitating Totem Crystals.
class VillagerSystem {
public:
    void InitializeFromIsland(const sim::IslandHeightfield& hf);

    VillagerTickResult StepTick(
        float dt,
        const sim::IslandHeightfield& hf,
        const uint32_t walkMaskBits[128],
        const std::vector<float>& villageHps,
        const std::vector<bool>& villageSafe);

    const std::vector<TotemRuntimeState>& Totems() const noexcept { return totems_; }
    const std::vector<LivingAgent>& Agents() const noexcept { return agents_; }
    const std::vector<rhi::AnimAgentGPU>& PackedGpuAgents() const noexcept { return gpuAgents_; }
    const AgentDrawRanges& DrawRanges() const noexcept { return ranges_; }

    int AwakenedTotemCount() const noexcept;
    int TotalTotemCount() const noexcept { return static_cast<int>(totems_.size()); }
    int ActiveVillagerCount() const noexcept { return static_cast<int>(ranges_.villagerCount); }
    bool IsPassageOpen() const noexcept { return passageOpen_; }

    void SetPriorityTotem(int idx) noexcept;
    int PriorityTotem() const noexcept { return priorityTotemIdx_; }
    void TriggerZealSurge(float durationSec) noexcept { zealTimer_ = std::max(zealTimer_, durationSec); }
    float ZealTimer() const noexcept { return zealTimer_; }

private:
    void RebuildGpuBuffer();

    std::vector<sim::VillageSite> villages_;
    std::vector<TotemRuntimeState> totems_;
    std::vector<LivingAgent> agents_;
    std::vector<rhi::AnimAgentGPU> gpuAgents_;
    AgentDrawRanges ranges_{};
    uint32_t rngState_ = 1337u;
    bool passageOpen_ = false;
    int priorityTotemIdx_ = -1;
    float zealTimer_ = 0.0f;
};

} // namespace primordia::game
