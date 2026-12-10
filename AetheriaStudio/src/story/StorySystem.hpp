#pragma once

#include "core/Config.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace primordia::story {

enum class Speaker : uint8_t {
    Archive    = 0, // Solar Gold — Colony Exodus Archive
    AEGIS      = 1, // Crimson — Ruthless Directorate Command AI (Antagonist)
    KAI0       = 2, // Emerald — Defector Geo-Manipulator Unit (Surface Ally)
    LUX7       = 3, // Cyan — Orbital Prism Foundry Engineer AI (Orbital Ally)
    Pathfinder = 4  // Amber — Human Colony Pathfinder Lead
};

enum class CutsceneStage : uint8_t {
    SurfaceVeridia = 0, // Live SceneRenderer 3D volcanic island & KAI-0
    OrbitalFoundry = 1  // Live HelioclastRenderer 3D Planet Veridia, Prism Foundry & Eclipse Sovereign
};

struct CutsceneSlide {
    CutsceneStage stage = CutsceneStage::SurfaceVeridia;
    int shotId = 0;
    Speaker speaker = Speaker::Archive;
    std::string speakerTag;
    std::string headline;
    std::string text;
};

struct CutsceneSpec {
    int id = 0;
    std::string title;
    std::string actLabel;
    std::vector<CutsceneSlide> slides;
    int decisionAct = 0; // 0=none, 1=Act I Command Decision, 2=Act II Command Decision
};

struct DirectorateLog {
    std::string code;
    std::string title;
    Speaker author = Speaker::Archive;
    std::string body;
    int requiredStarsOrWave = 0; // 0 = unlocked at start
};

struct HoloCommMsg {
    Speaker speaker = Speaker::KAI0;
    std::string title;
    std::string body;
    float duration = 5.5f;
    float age = 0.0f;
    bool urgent = false;
};

struct WarRoomStatus {
    int surfaceStabilityPct = 0;
    int orbitalIntegrityPct = 0;
    int overallWarPct = 0;
    bool tectonicCapacitorUnlocked = false; // PRIMORDIA -> HELIOCLAST (+12% laser wattage)
    bool orbitalCryoBeamUnlocked = false;   // HELIOCLAST -> PRIMORDIA (+25% Jellify duration)
    int unlockedLogs = 2;
};

struct StoryState {
    bool prologueSeen = false;
    bool act2TwistSeen = false;
    bool orbitalIntroSeen = false;
    bool bossIntroSeen = false;
    bool epilogueSeen = false;

    int act1Choice = 0; // 0=Undecided, 1=Shield Veridia, 2=Overclock Foundry
    int act2Choice = 0; // 0=Undecided, 1=Stabilize Mantle, 2=Arm Orbital Array

    // Live 3D Hangar Customizer (synced directly with RenderConfig)
    int coreChassis = 0;    // 0=Obsidian Sphere, 1=Crystal Octahedron, 2=Orbital Gyro-Ring, 3=Star Prism
    int coreColorTheme = 0; // 0=Bio-Emerald, 1=Solar Gold, 2=Cobalt Plasma, 3=Rogue Crimson
    int primModule = 0;     // 0=Wide-Aperture Scoop, 1=Cryo-Stabilizer, 2=Seismic Bastion
    int foundryTheme = 0;   // 0=Obsidian Gold, 1=Deep Cobalt, 2=Crimson Forge, 3=Astral Pearl
    int helioLoadout = 0;   // 0=Prism Architect, 1=Overclock Striker, 2=Singularity Tactician

    void Load();
    void Save() const;
    void SyncToConfig(RenderConfig& cfg) const noexcept;
    void SyncFromConfig(const RenderConfig& cfg) noexcept;
};

class StoryManager {
public:
    static const std::vector<CutsceneSpec>& AllCutscenes();
    static const CutsceneSpec& GetCutscene(int id);
    static const std::vector<DirectorateLog>& AllLogs();
    static WarRoomStatus ComputeWarRoom(int primStars, int helioBestWave, int helioBosses) noexcept;

    static const char* CoreChassisName(int idx) noexcept;
    static const char* CoreColorName(int idx) noexcept;
    static const char* PrimModuleName(int idx) noexcept;
    static const char* PrimModuleDesc(int idx) noexcept;
    static const char* FoundryThemeName(int idx) noexcept;
    static const char* HelioLoadoutName(int idx) noexcept;
    static const char* HelioLoadoutDesc(int idx) noexcept;

    // Live Holo-Comms notification queue (active during gameplay)
    void PushComm(Speaker speaker, const std::string& title, const std::string& body, float duration = 5.5f, bool urgent = false);
    void StepComms(float dt);
    void ClearComms() noexcept;
    const HoloCommMsg* ActiveComm() const noexcept { return activeCommValid_ ? &activeComm_ : nullptr; }
    void DismissActiveComm() noexcept;
    bool ConsumeNewCommTrigger() noexcept {
        bool v = newCommTriggered_;
        newCommTriggered_ = false;
        return v;
    }

    StoryState& State() noexcept { return state_; }
    const StoryState& State() const noexcept { return state_; }

private:
    StoryState state_{};
    std::deque<HoloCommMsg> queue_;
    HoloCommMsg activeComm_{};
    bool activeCommValid_ = false;
    bool newCommTriggered_ = false;
};

} // namespace primordia::story
