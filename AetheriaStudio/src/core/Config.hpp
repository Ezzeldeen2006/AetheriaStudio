#pragma once

#include <cstdint>
#include <string>

namespace primordia {

enum class DebugViewMode : int {
    FinalLit = 0,
    GAlbedo = 1,
    GNormal = 2,
    GDepthLinear = 3,
    GEntityId = 4,
    CsmCascades = 5,
    QuadView = 6,
    SimWaterDepth = 7,
    SimWaterVelocity = 8,
    SimWaterFlux = 9,
    SimTerrainHeight = 10,
    SimLavaTemp = 11,
    SimObsidian = 12,
    SimVegFire = 13,
    PassGtao = 14
};

inline const char* DebugViewName(DebugViewMode mode) {
    switch (mode) {
        case DebugViewMode::FinalLit:         return "Final Lit (AgX + Bloom)";
        case DebugViewMode::GAlbedo:          return "G-Buffer Albedo";
        case DebugViewMode::GNormal:          return "G-Buffer World Normals";
        case DebugViewMode::GDepthLinear:     return "Linearized Reversed-Z Depth";
        case DebugViewMode::GEntityId:        return "Entity ID (GL_R32UI)";
        case DebugViewMode::CsmCascades:      return "CSM Cascade Splits";
        case DebugViewMode::QuadView:         return "2x2 Quad View";
        case DebugViewMode::SimWaterDepth:    return "Sim: Water Depth";
        case DebugViewMode::SimWaterVelocity: return "Sim: Water Velocity";
        case DebugViewMode::SimWaterFlux:     return "Sim: Water Pipe Flux";
        case DebugViewMode::SimTerrainHeight: return "Sim: Terrain + Sand Height";
        case DebugViewMode::SimLavaTemp:      return "Sim: Lava & Temperature";
        case DebugViewMode::SimObsidian:      return "Sim: Obsidian Solidification";
        case DebugViewMode::SimVegFire:       return "Sim: Vegetation / Fire / Wetness";
        case DebugViewMode::PassGtao:         return "Pass: GTAO Ambient Occlusion";
        default:                              return "Final Lit (AgX + Bloom)";
    }
}

struct RenderConfig {
    bool enableCSM = true;
    bool enableIBL = true;
    bool enableGTAO = true;
    bool enableWater = true;
    bool enableLava = true;
    bool enableParticles = true;
    bool enableVolumetrics = true;
    bool enableBloom = true;
    bool enableAgX = true;
    bool enableFoliage = true;
    bool wireframe = false;
    bool inspectorOpen = false;

    DebugViewMode debugView = DebugViewMode::FinalLit;

    // Orbital sun angles (degrees)
    float sunAzimuthDeg = 46.0f;
    float sunElevationDeg = 27.0f;
    float sunIntensity = 4.6f;
    float exposure = 1.05f;
    float bloomMix = 0.032f;

    // Shadow configuration
    float shadowBiasBase = 0.00045f;
    float shadowSlopeBias = 0.0018f;
    float csmLambda = 0.70f;
    float csmZMult = 6.0f;

    // Fluid & elemental simulation toggles
    bool waterSimRunning = true;
    bool springEnabled = false;     // OFF by default! No mystery water coming from volcano!
    bool closedBasinMode = false;
    float springRate = 4.5f;
    float pipeArea = 2.4f;
    float eruptionRate = 0.0f;      // Driven by disasters or F9 demo / Inspector trigger
    float rainRate = 0.0f;
    float stillWaterTimer = 0.0f;

    // Player-facing audio settings (adjustable via Quick Settings drawer)
    float masterVolume = 0.45f;
    float musicVolume = 0.55f;
    bool audioMuted = false;

    // Cinematic shader effects, dynamic storm lightning & Scout POV camera
    float visorOpen = 1.0f;         // 0.0 = closed optical shutter, 1.0 = full open
    float visorGlitch = 0.0f;       // [0..1] chromatic scanline interference
    float lightningFlash = 0.0f;    // [0..1] real-time storm lightning intensity
    float lightningAzimuth = 0.45f; // radians azimuth of sky lightning bolt
    bool scoutPovActive = false;    // [F2] toggle ground/deck-level POV camera

    // Live 3D Hangar Customizer & Tactical Loadouts
    int coreChassis = 0;            // 0=Sphere, 1=Octahedron, 2=Gyro-Ring, 3=Star-Prism
    int coreColorTheme = 0;         // 0=Bio-Emerald, 1=Solar Gold, 2=Cobalt Plasma, 3=Rogue Crimson
    int primModule = 0;             // 0=Wide Scoop, 1=Cryo-Stabilizer, 2=Seismic Bastion
    int foundryTheme = 0;           // 0=Obsidian Gold, 1=Deep Cobalt, 2=Crimson Forge, 3=Astral Pearl
    int helioLoadout = 0;           // 0=Prism Architect, 1=Overclock Striker, 2=Singularity Tactician
};

struct AppConfig {
    int width = 1280;
    int height = 720;
    bool headless = false;
    bool vsync = true;
    uint64_t seed = 42;
    std::string windowTitle = "AETHERIA STUDIO - HELIOCLAST & PRIMORDIA [OpenGL 4.6 Core]";
};

} // namespace primordia
