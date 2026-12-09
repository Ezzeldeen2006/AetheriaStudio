#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace primordia::harness {

enum class ScriptCmdType : uint8_t {
    WaitTicks,
    SetTargetCam,   // target x y z distance yawDeg pitchDeg
    SetSun,         // sun azimuthDeg elevationDeg
    SetView,        // view final|albedo|normal|depth|entity|csm|quad|water|vel|flux|height
    SetInspector,   // inspector on|off
    CaptureShot,    // shot <name>
    SetParam,       // set key value
    WaterMode,      // water_mode closed|ocean
    ResetWater,     // reset_water empty|ocean
    SpringToggle,   // spring on|off
    SpawnWater,     // spawn_water x z radius addedHeight
    SpawnLava,      // spawn_lava x z radius addedHeight
    EruptRate,      // erupt rate
    Inhale,         // inhale x z ticks [auto|sand|water|lava]
    Exhale,         // exhale x z ticks
    BrushRadius,    // brush_radius r
    Power,          // power petrify|rain|uplift|still|wildfire x z [radius]
    LoadLevel,      // level L01..L08
    SetHud,         // hud on|off
    SetMenu,        // menu on|off
    SetHelp,        // help on|off
    SetCampaignMap, // campaign on|off
    SetSandbox,     // sandbox on|off [archetype]
    SetArchetype,   // archetype cove|atoll|twin|canyon|shattered|citadel
    DemoPreset,     // demo 9|10|11
    Tsunami,        // tsunami west|east|north|south height durationTicks
    StepSim,        // step_sim N (fast-forward N deterministic GPU fluid ticks)
    OrbitMotion,    // orbit dyawPerTick dpitchPerTick ddistPerTick
    LightningStrike // lightning intensity azimuthRad
};

struct ScriptCommand {
    ScriptCmdType type = ScriptCmdType::WaitTicks;
    uint64_t waitTicks = 0;
    float f[6]{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    int iVal = 0;
    bool flag = false;
    std::string textA;
    std::string textB;
};

class ScriptRunner {
public:
    bool LoadFromFile(const std::filesystem::path& path);
    bool LoadFromString(const std::string& content);

    std::vector<ScriptCommand> AdvanceTick();

    bool Empty() const noexcept { return commands_.empty(); }
    bool Finished() const noexcept { return cursor_ >= commands_.size() && pendingWait_ == 0; }
    size_t CommandCount() const noexcept { return commands_.size(); }

private:
    std::vector<ScriptCommand> commands_;
    size_t cursor_ = 0;
    uint64_t pendingWait_ = 0;
};

} // namespace primordia::harness
