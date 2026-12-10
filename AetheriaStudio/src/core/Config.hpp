#pragma once

#include <algorithm>
#include <cctype>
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

enum class GraphicsQuality : int {
    Low = 0,
    Medium = 1,
    High = 2,
    Ultra = 3
};

inline const char* GraphicsQualityName(GraphicsQuality q) noexcept {
    switch (q) {
        case GraphicsQuality::Low:    return "Low";
        case GraphicsQuality::Medium: return "Medium";
        case GraphicsQuality::High:   return "High";
        case GraphicsQuality::Ultra:  return "Ultra";
        default:                      return "High";
    }
}

struct RenderConfig {
    GraphicsQuality quality = GraphicsQuality::High;
    float renderScale = 1.0f;       // [0.55..1.0] 3D internal resolution scale (UI stays 100% native crisp!)
    int csmResolution = 1536;       // Dynamic shadow map resolution (768 / 1024 / 1536 / 2048)
    bool staggerFarCsm = false;     // Alternate far cascades (c=2,3) every other frame on Low/Medium
    int particleBudget = 24576;     // Instanced GPU particle draw cap (8192..32768)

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

inline void ApplyGraphicsQualityPreset(RenderConfig& cfg, GraphicsQuality q) noexcept {
    cfg.quality = q;
    switch (q) {
        case GraphicsQuality::Low:
            cfg.renderScale       = 0.72f;
            cfg.csmResolution     = 768;
            cfg.staggerFarCsm     = true;
            cfg.particleBudget    = 8192;
            cfg.enableCSM         = true;
            cfg.enableIBL         = true;
            cfg.enableGTAO        = false;
            cfg.enableVolumetrics = false;
            cfg.enableBloom       = true;
            cfg.enableFoliage     = true;
            break;
        case GraphicsQuality::Medium:
            cfg.renderScale       = 0.85f;
            cfg.csmResolution     = 1024;
            cfg.staggerFarCsm     = true;
            cfg.particleBudget    = 16384;
            cfg.enableCSM         = true;
            cfg.enableIBL         = true;
            cfg.enableGTAO        = true;
            cfg.enableVolumetrics = true;
            cfg.enableBloom       = true;
            cfg.enableFoliage     = true;
            break;
        case GraphicsQuality::High:
            cfg.renderScale       = 1.00f;
            cfg.csmResolution     = 1536;
            cfg.staggerFarCsm     = false;
            cfg.particleBudget    = 24576;
            cfg.enableCSM         = true;
            cfg.enableIBL         = true;
            cfg.enableGTAO        = true;
            cfg.enableVolumetrics = true;
            cfg.enableBloom       = true;
            cfg.enableFoliage     = true;
            break;
        case GraphicsQuality::Ultra:
        default:
            cfg.renderScale       = 1.00f;
            cfg.csmResolution     = 2048;
            cfg.staggerFarCsm     = false;
            cfg.particleBudget    = 32768;
            cfg.enableCSM         = true;
            cfg.enableIBL         = true;
            cfg.enableGTAO        = true;
            cfg.enableVolumetrics = true;
            cfg.enableBloom       = true;
            cfg.enableFoliage     = true;
            break;
    }
}

inline GraphicsQuality DetectRecommendedQuality(const std::string& vendor, const std::string& renderer) {
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    };
    const std::string v = lower(vendor);
    const std::string r = lower(renderer);

    // Software / basic renderers -> Low
    if (r.find("microsoft basic") != std::string::npos || r.find("llvmpipe") != std::string::npos ||
        r.find("swiftshader") != std::string::npos || r.find("software") != std::string::npos) {
        return GraphicsQuality::Low;
    }

    // Intel GPUs: Arc discrete -> High, Iris Xe / Iris Plus -> Medium, UHD / HD -> Low
    if (v.find("intel") != std::string::npos || r.find("intel") != std::string::npos) {
        if (r.find("arc") != std::string::npos) return GraphicsQuality::High;
        if (r.find("iris") != std::string::npos) return GraphicsQuality::Medium;
        return GraphicsQuality::Low;
    }

    // NVIDIA GPUs
    if (v.find("nvidia") != std::string::npos || r.find("geforce") != std::string::npos || r.find("rtx") != std::string::npos) {
        if (r.find("mx") != std::string::npos || r.find("gt ") != std::string::npos ||
            r.find("gtx 6") != std::string::npos || r.find("gtx 7") != std::string::npos ||
            r.find("gtx 8") != std::string::npos || r.find("gtx 9") != std::string::npos) {
            return GraphicsQuality::Low;
        }
        if (r.find("gtx 1050") != std::string::npos || r.find("gtx 1060") != std::string::npos ||
            r.find("gtx 1650") != std::string::npos) {
            return GraphicsQuality::Medium;
        }
        if (r.find("rtx 3070") != std::string::npos || r.find("rtx 3080") != std::string::npos ||
            r.find("rtx 3090") != std::string::npos || r.find("rtx 4070") != std::string::npos ||
            r.find("rtx 4080") != std::string::npos || r.find("rtx 4090") != std::string::npos ||
            r.find("rtx 50") != std::string::npos) {
            return GraphicsQuality::Ultra;
        }
        return GraphicsQuality::High; // RTX 2060/3050/3060/4050/4060, GTX 1070/1080/1660
    }

    // AMD GPUs
    if (v.find("amd") != std::string::npos || v.find("ati") != std::string::npos || r.find("radeon") != std::string::npos) {
        if (r.find("rx 67") != std::string::npos || r.find("rx 68") != std::string::npos ||
            r.find("rx 69") != std::string::npos || r.find("rx 77") != std::string::npos ||
            r.find("rx 78") != std::string::npos || r.find("rx 79") != std::string::npos ||
            r.find("rx 90") != std::string::npos) {
            return GraphicsQuality::Ultra;
        }
        if (r.find("rx 5") != std::string::npos || r.find("rx 6") != std::string::npos || r.find("rx 7") != std::string::npos) {
            return GraphicsQuality::High;
        }
        if (r.find("780m") != std::string::npos || r.find("680m") != std::string::npos || r.find("890m") != std::string::npos) {
            return GraphicsQuality::Medium;
        }
        // Generic "AMD Radeon(TM) Graphics" / Vega integrated APUs -> Low/Medium
        return GraphicsQuality::Low;
    }

    return GraphicsQuality::Medium;
}

struct AppConfig {
    int width = 1280;
    int height = 720;
    bool headless = false;
    bool vsync = true;
    bool glDebug = false;
    uint64_t seed = 42;
    std::string windowTitle = "AETHERIA STUDIO - HELIOCLAST & PRIMORDIA [OpenGL 4.6 Core]";
};

} // namespace primordia
