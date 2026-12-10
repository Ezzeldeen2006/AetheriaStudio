#pragma once

#include "core/Camera.hpp"
#include "rhi/GpuTypes.hpp"
#include "sim/IslandGenerator.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>

namespace primordia::game {

enum class BreathMaterial : int {
    None  = 0,
    Sand  = 1,
    Water = 2,
    Lava  = 3,
    Soil  = 4
};

inline const char* BreathMaterialName(BreathMaterial m) {
    switch (m) {
        case BreathMaterial::Sand:  return "Golden Sand";
        case BreathMaterial::Water: return "Ocean Water";
        case BreathMaterial::Lava:  return "Molten Lava";
        case BreathMaterial::Soil:  return "Fertile Soil";
        default:                    return "Empty (Ready)";
    }
}

struct BreathState {
    glm::vec2 cursorXZ{0.0f, 36.0f};
    float cursorY = 0.0f;
    float radius = 20.0f;
    bool cursorValid = true;

    BreathMaterial pickupFilter = BreathMaterial::None; // None = Auto-detect from live GPU cursor probe
    BreathMaterial carried = BreathMaterial::None;
    float fill = 0.0f;         // [0.0, 1.0] carried Breath orb fullness
    float carriedTempC = 1150.0f;
    int activeMode = 0;        // 0 = idle, 1 = inhaling, 2 = exhaling

    // Live GPU surface probe under Spirit cursor (drives diegetic hover tag!)
    BreathMaterial hoveredMat = BreathMaterial::None;
    float hoveredDepthM = 0.0f;
};

// "Breath of the World" elemental god-hand controller:
// Ray-marches mouse cursor onto heightfield/sea, resolves live GPU material probes,
// manages mass-conserving Inhale (LMB) / Exhale (RMB), and supports scripted playback.
class BreathController {
public:
    void Reset();

    // Computes world-space terrain/water ray intersection from viewport pixel coordinates
    bool UpdateCursorFromMouse(
        const Camera& camera,
        const sim::IslandHeightfield& hf,
        float mouseX, float mouseY,
        float viewportW, float viewportH);

    // Directly sets cursor XZ (used by scripted playtests & replay playback)
    void SetCursorWorldXZ(float worldX, float worldZ, const sim::IslandHeightfield& hf);

    // Syncs live cursor surface height & auto-detected material from async GPU cursor probe
    void SyncGpuCursorProbe(const glm::vec4& cursorSample, float seaLevel);

    // Advances one fixed 1/60s simulation tick and builds the BrushUBO command for breath_brush.comp
    rhi::BrushUBO StepTick(bool wantInhale, bool wantExhale, float dt);

    // Scripted hold helper (plays Inhale or Exhale at worldXZ for N deterministic ticks)
    void StartScriptedAction(int mode, float worldX, float worldZ, int ticks, BreathMaterial filter, const sim::IslandHeightfield& hf);
    bool HasScriptedAction() const noexcept { return scriptedTicksLeft_ > 0; }

    void AdjustRadius(float delta) noexcept;
    void SetRadius(float r) noexcept;
    void SetPickupFilter(BreathMaterial f) noexcept { state_.pickupFilter = f; }

    const BreathState& State() const noexcept { return state_; }
    glm::vec3 OrbWorldPosition(float simTime) const noexcept;
    float OrbWorldRadius() const noexcept;

    void UpdateRibbon(float dt, float simTime) noexcept;
    const std::array<glm::vec3, 16>& RibbonPoints() const noexcept { return spiritRibbon_; }

private:
    BreathMaterial ResolveInhaleMaterial() const noexcept;

    BreathState state_;
    glm::vec4 lastCursorProbe_{0.0f, 0.0f, 0.0f, 0.0f};
    float seaLevel_ = 0.0f;
    bool hasGpuProbe_ = false;
    std::array<glm::vec3, 16> spiritRibbon_{};
    bool ribbonInit_ = false;

    int scriptedMode_ = 0;
    int scriptedTicksLeft_ = 0;
    BreathMaterial scriptedFilter_ = BreathMaterial::None;
};

} // namespace primordia::game
