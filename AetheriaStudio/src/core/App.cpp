#include "core/App.hpp"

#include "core/Log.hpp"
#include "harness/FrameCapture.hpp"
#include "harness/JsonReport.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>

namespace primordia {

namespace {

std::filesystem::path ResolveShaderRoot() {
    std::error_code ec;
    if (std::filesystem::exists("shaders/common/bindings.glsl", ec)) {
        return std::filesystem::path("shaders");
    }
    if (std::filesystem::exists("../shaders/common/bindings.glsl", ec)) {
        return std::filesystem::path("../shaders");
    }
    if (std::filesystem::exists("../../shaders/common/bindings.glsl", ec)) {
        return std::filesystem::path("../../shaders");
    }
    return std::filesystem::path("shaders");
}

bool RaySphereHit(const glm::vec3& ro, const glm::vec3& rd, const glm::vec3& center, float radius, float& outT) noexcept {
    glm::vec3 oc = ro - center;
    float b = glm::dot(oc, rd);
    float c = glm::dot(oc, oc) - radius * radius;
    float h = b * b - c;
    if (h < 0.0f) return false;
    float t = -b - std::sqrt(h);
    if (t > 0.05f) {
        outT = t;
        return true;
    }
    return false;
}

void SpawnHelioAbilityBurst(
    helioclast::HelioclastRenderer& renderer,
    glm::vec2 posXZ,
    glm::vec3 color,
    float ringScale) {
    std::vector<helioclast::HelioParticleEvent> fx;
    fx.reserve(19);
    fx.push_back(helioclast::HelioParticleEvent{
        glm::vec3(posXZ.x, 1.4f, posXZ.y),
        glm::vec3(0.0f),
        color,
        ringScale,
        0.55f,
        1
    });
    for (int i = 0; i < 18; ++i) {
        float ang = static_cast<float>(i) * (6.2831853f / 18.0f);
        float spd = 8.0f + static_cast<float>((i * 5) % 9) * 1.4f;
        fx.push_back(helioclast::HelioParticleEvent{
            glm::vec3(posXZ.x, 1.8f, posXZ.y),
            glm::vec3(std::cos(ang) * spd, 4.5f + static_cast<float>(i % 4) * 1.8f, std::sin(ang) * spd),
            color,
            1.1f + static_cast<float>(i % 3) * 0.35f,
            0.65f,
            0
        });
    }
    renderer.SpawnParticles(fx);
}

} // namespace

DebugViewMode App::ParseDebugView(const std::string& name) {
    if (name == "albedo") return DebugViewMode::GAlbedo;
    if (name == "normal" || name == "normals") return DebugViewMode::GNormal;
    if (name == "depth") return DebugViewMode::GDepthLinear;
    if (name == "entity" || name == "id") return DebugViewMode::GEntityId;
    if (name == "csm" || name == "shadows") return DebugViewMode::CsmCascades;
    if (name == "quad") return DebugViewMode::QuadView;
    if (name == "water" || name == "water_depth") return DebugViewMode::SimWaterDepth;
    if (name == "vel" || name == "velocity") return DebugViewMode::SimWaterVelocity;
    if (name == "flux") return DebugViewMode::SimWaterFlux;
    if (name == "height" || name == "terrain") return DebugViewMode::SimTerrainHeight;
    if (name == "lava") return DebugViewMode::SimLavaTemp;
    if (name == "obsidian") return DebugViewMode::SimObsidian;
    if (name == "veg" || name == "fire") return DebugViewMode::SimVegFire;
    if (name == "gtao" || name == "ao") return DebugViewMode::PassGtao;
    return DebugViewMode::FinalLit;
}

void App::ShutdownAll() {
    cutsceneUi_.Shutdown();
    recorder_.StopRecording();
    audio_.Shutdown();
    inspector_.Shutdown();
    helioRenderer_.Shutdown();
    renderer_.Shutdown();
    profiler_.Shutdown();
    shaders_.Shutdown();
    glContext_.Shutdown();
}

void App::ClearInteractiveDragState() noexcept {
    orbiting_ = false;
    rmbWasDown_ = false;
    rmbStartedEmpty_ = false;
    wantInhale_ = false;
    wantExhale_ = false;
    leftShiftWasDown_ = false;
    helioDraggingConstructId_ = -1;
    helioDraggingAim_ = false;
    helioDragExceededDeadzone_ = false;
    helioRmbCancelActive_ = false;
    pendingScroll_ = 0.0;
}

story::CutsceneAudioState App::BuildCutsceneAudioState() const noexcept {
    story::CutsceneAudioState st;
    st.audioEnabled = audio_.IsRunning() && !isHeadless_;
    st.voicePlaying = audio_.IsVoicePlaying();
    st.voiceLevel = audio_.VoiceLevel();
    st.voiceProgress = audio_.VoiceProgress();
    st.voiceDurationSec = audio_.VoiceDurationSec();
    return st;
}

void App::ResetTransientSessionState() {
    timeStep_.SetPaused(false);
    timeStep_.SetTimeScale(1.0f);
    showHelpModal_ = false;
    showCampaignMap_ = false;
    showQuickSettings_ = false;
    zenPhotoMode_ = false;
    radialWheelOpen_ = false;
    radialToggleSticky_ = false;
    radialUsedScroll_ = false;
    armedPowerSlot_ = -1;
    pendingPowerSlot_ = -1;
    pendingBlessing_ = 0;
    helioPlacementKind_ = -1;
    ClearInteractiveDragState();
    helioLmbWasDown_ = false;
    helioPendingFlare_ = false;
    helioPendingNova_ = false;
    helioPendingOrbital_ = false;
    helioPendingOrbitalFromHud_ = false;
    helioPendingStartWave_ = false;
    helioPendingDelete_ = false;
    helioPendingQuickKey_ = -1;
    suppressMouseUntilRelease_ = false;
    tacticalMapView_ = false;
    scoutPovActive_ = false;
    renderConfig_.scoutPovActive = false;
    camera_.SetScoutMode(false);
    camera_.SetScoutMinPitch(-14.0f);
    helioCamera_.SetScoutMode(false);
    helioCamera_.SetScoutMinPitch(2.0f);
    inGameCine_.active = false;
    visorActive_ = false;
    visorTimer_ = 0.0f;
    renderConfig_.visorOpen = 1.0f;
    renderConfig_.visorGlitch = 0.0f;
    renderConfig_.lightningFlash = 0.0f;
    lightningCooldown_ = 5.0f;
    aegisVoiceCooldown_ = 0.0f;
    aegisFirstStrikeVoiced_ = false;
    lastHoveredRadialWedge_ = -1;
    requestTsunamiKey_ = false;
    requestFloodKey_ = false;
    requestReloadShaders_ = false;
    requestResetHero_ = false;
    pendingDemoPreset_ = 0;
    scriptOrbitYaw_ = 0.0f;
    scriptOrbitPitch_ = 0.0f;
    scriptOrbitDist_ = 0.0f;
    renderConfig_.debugView = DebugViewMode::FinalLit;
    renderConfig_.wireframe = false;
    renderConfig_.stillWaterTimer = 0.0f;
    renderConfig_.rainRate = 0.0f;
    renderConfig_.eruptionRate = 0.0f;
    helioSim_.SetSelectedConstruct(-1);
    hud_.ResetTransientState(false);
    helioHud_.ResetTransientState(false);
    helioLastCommWave_ = 0;
    helioBossCommSent_ = false;
    helioBossCinePlayedForWave_ = false;
    story_.ClearComms();
    audio_.StopVoice();
    profiler_.ResetResults();
}

void App::FlushProfileStats(bool saveToDisk) {
    if (isHeadless_) return;
    auto& prof = arcadeHub_.Profile();
    prof.primordiaStars = std::max(prof.primordiaStars, director_.TotalEarnedStars());
    if (helioSessionDirty_ && !helioSim_.IsSandbox() && !helioSim_.IsBossShowcase()) {
        prof.helioBestWave = std::max(prof.helioBestWave, helioSim_.BestWaveReached());
        int deltaBosses = std::max(0, helioSim_.BossesDefeated() - helioRecordedBosses_);
        if (deltaBosses > 0) {
            prof.helioBossesDefeated += deltaBosses;
            helioRecordedBosses_ = helioSim_.BossesDefeated();
        }
        prof.helioHighScore = std::max(prof.helioHighScore, helioSim_.HighScore());
    }
    prof.savedGraphicsQuality = static_cast<int>(renderConfig_.quality);
    prof.hasSavedAudio = true;
    prof.savedAudioMuted = renderConfig_.audioMuted;
    prof.savedMasterVolume = renderConfig_.masterVolume;
    prof.savedMusicVolume = renderConfig_.musicVolume;
    if (saveToDisk) {
        arcadeHub_.SaveProfile();
    }
}

void App::ResetHeroCamera(bool resetSun) {
    // Close, dramatic From Dust-inspired framing looking across the village & bay toward the volcano
    scoutPovActive_ = false;
    renderConfig_.scoutPovActive = false;
    camera_.SetScoutMode(false);
    inGameCine_.active = false;
    const auto& hf = renderer_.Heightfield();
    glm::vec3 focus = glm::mix(hf.stats.villageSpot, hf.stats.calderaCenter, 0.35f);
    focus.y = std::max(focus.y, 12.0f);
    camera_.SetLookTarget(focus, 175.0f, 22.0f, 24.0f);
    tacticalMapView_ = false;
    if (resetSun) {
        renderConfig_.sunAzimuthDeg = 46.0f;
        renderConfig_.sunElevationDeg = 27.0f;
    }
}

void App::FocusCameraOnLevelStart() {
    scoutPovActive_ = false;
    renderConfig_.scoutPovActive = false;
    camera_.SetScoutMode(false);
    const auto& hf = renderer_.Heightfield();
    glm::vec3 vPos = hf.stats.villageSpot;
    glm::vec3 cPos = hf.stats.calderaCenter;
    glm::vec2 toCal = glm::vec2(cPos.x - vPos.x, cPos.z - vPos.z);
    float yaw = (glm::length(toCal) > 1.0f) ? glm::degrees(std::atan2(-toCal.x, -toCal.y)) : 22.0f;
    glm::vec3 target = glm::mix(vPos, cPos, 0.28f);
    target.y = std::max(target.y, 10.0f);
    camera_.SetLookTarget(target, 380.0f, yaw, 40.0f);
    camera_.FlyTo(target, 165.0f, yaw, 24.0f, 1.05f);
    tacticalMapView_ = false;
}

void App::ToggleTacticalMapView() {
    if (scoutPovActive_) {
        ToggleScoutPov();
    }
    tacticalMapView_ = !tacticalMapView_;
    if (tacticalMapView_) {
        camera_.FlyTo(glm::vec3(0.0f, 14.0f, 0.0f), 440.0f, camera_.YawDeg(), 42.0f, 0.65f);
    } else {
        const auto& hf = renderer_.Heightfield();
        glm::vec3 target = glm::mix(hf.stats.villageSpot, hf.stats.calderaCenter, 0.28f);
        target.y = std::max(target.y, 10.0f);
        camera_.FlyTo(target, 165.0f, camera_.YawDeg(), 24.0f, 0.65f);
    }
}

void App::ToggleScoutPov() {
    scoutPovActive_ = !scoutPovActive_;
    renderConfig_.scoutPovActive = scoutPovActive_;

    if (activeExp_ == ActiveExperience::Helioclast) {
        if (scoutPovActive_) {
            savedCamTarget_ = helioCamera_.Target();
            savedCamDist_   = helioCamera_.Distance();
            savedCamYaw_    = helioCamera_.YawDeg();
            savedCamPitch_  = helioCamera_.PitchDeg();
            helioCamera_.SetScoutMinPitch(2.0f);
            helioCamera_.SetScoutMode(true);
            helioCamera_.FlyTo(glm::vec3(0.0f, 3.2f, 0.0f), 32.0f, helioCamera_.YawDeg(), 6.0f, 0.65f);
        } else {
            helioCamera_.SetScoutMode(false);
            helioCamera_.FlyTo(savedCamTarget_, savedCamDist_, savedCamYaw_, savedCamPitch_, 0.55f);
        }
        return;
    }

    if (activeExp_ == ActiveExperience::Primordia) {
        tacticalMapView_ = false;
        if (scoutPovActive_) {
            savedCamTarget_ = camera_.Target();
            savedCamDist_   = camera_.Distance();
            savedCamYaw_    = camera_.YawDeg();
            savedCamPitch_  = camera_.PitchDeg();
            camera_.SetScoutMinPitch(-14.0f);
            camera_.SetScoutMode(true);

            const auto& hf = renderer_.Heightfield();
            glm::vec3 spot = hf.stats.villageSpot;
            float lookYaw = 18.0f;
            float lookPitch = -4.0f;
            if (renderer_.Fluid().IsTsunamiActive()) {
                // Stand near the coastal beach looking straight out & UP at the incoming breaking tsunami!
                int edge = renderer_.Fluid().TsunamiEdge();
                if (edge == 3) { spot = glm::vec3(0.0f, 0.0f, 74.0f); lookYaw = 180.0f; }
                else if (edge == 2) { spot = glm::vec3(0.0f, 0.0f, -74.0f); lookYaw = 0.0f; }
                else if (edge == 0) { spot = glm::vec3(-74.0f, 0.0f, 0.0f); lookYaw = 90.0f; }
                else { spot = glm::vec3(74.0f, 0.0f, 0.0f); lookYaw = -90.0f; }
                lookPitch = -5.5f;
            } else {
                glm::vec2 toCal(hf.stats.calderaCenter.x - spot.x, hf.stats.calderaCenter.z - spot.z);
                if (glm::length(toCal) > 1.0f) {
                    lookYaw = glm::degrees(std::atan2(-toCal.x, -toCal.y));
                }
            }
            float gh = std::max(hf.SampleHeight(spot.x, spot.z), renderer_.Fluid().SeaLevel()) + 4.2f;
            camera_.FlyTo(glm::vec3(spot.x, gh, spot.z), 10.0f, lookYaw, lookPitch, 0.65f);
        } else {
            camera_.SetScoutMode(false);
            camera_.FlyTo(savedCamTarget_, savedCamDist_, savedCamYaw_, savedCamPitch_, 0.55f);
        }
    }
}

void App::TriggerVisorAwakening(const char* theaterLabel, bool isHeadless) {
    if (isHeadless || cliVisorOverride_) return;
    visorActive_ = true;
    visorTimer_ = 0.0f;
    visorTheaterLabel_ = theaterLabel ? theaterLabel : "AETHERIA THEATER";
    renderConfig_.visorOpen = 0.0f;
    renderConfig_.visorGlitch = 0.92f;
}

void App::StartPrimordiaIntroCinematic(bool isHeadless, bool forceDemo, bool briskPostPrologue) {
    if (isHeadless && !forceDemo) return;
    ClearInteractiveDragState();
    scoutPovActive_ = false;
    renderConfig_.scoutPovActive = false;
    camera_.SetScoutMode(false);
    tacticalMapView_ = false;

    const auto& hf = renderer_.Heightfield();
    const auto& lvl = director_.ActiveLevel();
    glm::vec3 vPos = hf.stats.villageSpot;
    glm::vec3 cPos = hf.stats.calderaCenter;
    glm::vec2 toCal(cPos.x - vPos.x, cPos.z - vPos.z);
    float heroYaw = (glm::length(toCal) > 1.0f) ? glm::degrees(std::atan2(-toCal.x, -toCal.y)) : 22.0f;
    glm::vec3 heroTarget = glm::mix(vPos, cPos, 0.28f);
    heroTarget.y = std::max(heroTarget.y, 10.0f);
    glm::vec3 villageTarget(vPos.x, std::max(vPos.y, 6.0f) + 5.0f, vPos.z);
    glm::vec3 calderaTarget(cPos.x, std::max(cPos.y, 24.0f) + 6.0f, cPos.z);

    inGameCine_ = InGameCinematic{};
    inGameCine_.active = true;
    inGameCine_.kind = 1;
    inGameCine_.returnTarget = heroTarget;
    inGameCine_.returnDist = 165.0f;
    inGameCine_.returnYaw = heroYaw;
    inGameCine_.returnPitch = 24.0f;
    float ghHero = std::max(hf.SampleHeight(heroTarget.x, heroTarget.z), renderer_.Fluid().SeaLevel());
    inGameCine_.kaiHeroPos = glm::vec3(heroTarget.x, ghHero + 24.0f, heroTarget.z);

    struct SectorBriefingEntry {
        const char* id;
        const char* rayaSub;
        const char* rayaWav;
        const char* kaiSub;
        const char* kaiWav;
    };
    static constexpr SectorBriefingEntry kSectorBriefings[] = {
        {"L02",
         "\"Sector Two, Obsidian Dam! A.E.G.I.S. cracked the central vent above our valley floor... if that lava reaches the coast, we lose the ridge!\"",
         "cine_prim_l02_raya.wav",
         "\"On approach, Commander. I will pour seawater straight across the magma flow to forge a permanent obsidian dam.\"",
         "cine_prim_l02_kai.wav"},
        {"L03",
         "\"Atoll Relay Grid is split across coral straits, KAI-0! Our pathfinders are marooned with tidal surges building offshore.\"",
         "cine_prim_l03_raya.wav",
         "\"Scanners locked on the shallow sandbars. I will build land causeways across the straits and shield the outer relays.\"",
         "cine_prim_l03_kai.wav"},
        {"L04",
         "\"Twin Calderas! Directorate seismic charges just woke both peaks at once... two coastal outposts are caught in the crossfire!\"",
         "cine_prim_l04_raya.wav",
         "\"Tracking dual magma plumes. Stay clear of the lava channels while I split my containment lines between both settlements.\"",
         "cine_prim_l04_kai.wav"},
        {"L05",
         "\"Canyon Hydro-Plant is redlining! The upper reservoir wall fractured, and flash floods are racing toward the valley hubs!\"",
         "cine_prim_l05_raya.wav",
         "\"Act One relay link is almost complete. I will divert the waterfall runoff and extinguish any ember fires along the canyon rim.\"",
         "cine_prim_l05_kai.wav"},
        {"L06",
         "\"Night of Twin Fires... A.E.G.I.S. is firing the orbital solar lance straight into the crust under storm cover! Visibility is near zero!\"",
         "cine_prim_l06_raya.wav",
         "\"Thermal optics calibrated for nightfall. Hold the perimeter while LUX-7 fights in orbit... I will lock down both lava fronts.\"",
         "cine_prim_l06_kai.wav"},
        {"L07",
         "\"Shattered Straits has four sea-stack outposts exposed on every channel! Directorate surges are converging from opposite horizons!\"",
         "cine_prim_l07_raya.wav",
         "\"Plotting sand bridges between all four sea-stacks. Keep your pathfinders moving toward each Terra-Relay once the crossings solidify.\"",
         "cine_prim_l07_kai.wav"},
        {"L08",
         "\"Crater Citadel! Three colony outposts are clinging to a flooded caldera rim while A.E.G.I.S. overloads the core right beneath us!\"",
         "cine_prim_l08_raya.wav",
         "\"High-pressure vents detected across the ring. I will reinforce the rim barriers and clear any basalt blockages along the ridge.\"",
         "cine_prim_l08_kai.wav"},
        {"L09",
         "\"Tidal Atoll alert! Three directional mega-tsunamis are stacking up from the North, South, and West... the coral ring is bare!\"",
         "cine_prim_l09_raya.wav",
         "\"Charging Cryo-Lock and Tectonic Uplift. I will raise outer basalt reefs to break the swells and freeze the crest before impact.\"",
         "cine_prim_l09_kai.wav"},
        {"L10",
         "\"Moonlit Canyon! Orbital cinder flares are igniting the terraced mesas while storm waterfalls swell the lower basin!\"",
         "cine_prim_l10_raya.wav",
         "\"Switching to atmospheric rain suppression. I will douse the mesa brushfires and channel the floodwaters safely to sea.\"",
         "cine_prim_l10_kai.wav"},
        {"L11",
         "\"Shattered Tempest! A.E.G.I.S. is throwing everything at once... wildfires, twin eruptions, and dual tidal walls across all four islands!\"",
         "cine_prim_l11_raya.wav",
         "\"Geo-Core running at full output, Commander. We are one sector from planetary lock... I will not let a single outpost fall.\"",
         "cine_prim_l11_kai.wav"},
        {"L12",
         "\"This is it... Veridia Cataclysm! A.E.G.I.S.'s final Purge Protocol is tearing the Citadel apart from land and sea!\"",
         "cine_prim_l12_raya.wav",
         "\"All reserve power routed to the surface relays. Quench the magma, freeze the mega-tsunamis, and end Directive Nine forever!\"",
         "cine_prim_l12_kai.wav"}
    };

    if (lvl.id == "L01" && briskPostPrologue) {
        // Coming straight out of Prologue Cutscene 0: brisk, non-repetitive KAI-0 touchdown beat!
        inGameCine_.beats.push_back(CineBeat{
            9.2f, glm::mix(villageTarget, heroTarget, 0.45f), heroTarget,
            110.0f, 165.0f, heroYaw - 28.0f, heroYaw, 17.0f, 24.0f,
            story::Speaker::KAI0,
            "UNIT KAI-0  //  OUTPOST ONE TOUCHDOWN",
            "\"Touchdown over Outpost One, Commander. I will scoop earth and water to quench the magma ridge... guide your pathfinders to the Terra-Relay.\"",
            "cine_prim_l01_deploy.wav",
            false
        });
    } else if (lvl.id == "L01") {
        // Direct L01 launch (skipped Prologue): full 3-beat voiced opening exchange
        inGameCine_.beats.push_back(CineBeat{
            7.8f, glm::mix(villageTarget, calderaTarget, 0.45f), calderaTarget,
            118.0f, 134.0f, heroYaw + 26.0f, heroYaw + 8.0f, 16.0f, 22.0f,
            story::Speaker::AEGIS,
            "A.E.G.I.S.  //  DIRECTORATE OVERSEER",
            "\"Purge Protocol active at Outpost One. Fault vents open... let the magma clear the valley.\"",
            "cine_prim_l01_b0.wav",
            true
        });
        inGameCine_.beats.push_back(CineBeat{
            8.0f, glm::mix(villageTarget, heroTarget, 0.5f), heroTarget,
            115.0f, 148.0f, heroYaw - 26.0f, heroYaw - 8.0f, 16.0f, 21.0f,
            story::Speaker::KAI0,
            "UNIT KAI-0  //  DEFECTOR GEO-CORE",
            "\"Tether severed, A.E.G.I.S. Commander Raya, stay behind the ridge... I am dropping to the coast.\"",
            "cine_prim_l01_b1.wav",
            false
        });
        inGameCine_.beats.push_back(CineBeat{
            9.0f, villageTarget, heroTarget,
            82.0f, 165.0f, heroYaw - 18.0f, heroYaw, 14.0f, 24.0f,
            story::Speaker::Pathfinder,
            "COMMANDER RAYA  //  VERIDIA OUTPOST ONE",
            "\"Copy that, KAI-0! Quench the lava into obsidian walls, and clear a safe route to our Terra-Relay!\"",
            "cine_prim_l01_b2.wav",
            false
        });
    } else {
        const SectorBriefingEntry* found = nullptr;
        for (const auto& entry : kSectorBriefings) {
            if (lvl.id == entry.id) { found = &entry; break; }
        }
        std::string rayaSub = found ? std::string(found->rayaSub) : ("\"" + lvl.name + " - " + lvl.subtitle + "\"");
        std::string rayaWav = found ? std::string(found->rayaWav) : "";
        std::string kaiSub  = found ? std::string(found->kaiSub)
                                    : "\"Geo-Core online over the sector. I will hold the coastline and secure the path to every Terra-Relay.\"";
        std::string kaiWav  = found ? std::string(found->kaiWav) : "cine_prim_generic_kai.wav";

        inGameCine_.beats.push_back(CineBeat{
            9.8f, villageTarget, glm::mix(villageTarget, calderaTarget, 0.45f),
            84.0f, 128.0f, heroYaw - 48.0f, heroYaw - 14.0f, 13.0f, 19.0f,
            story::Speaker::Pathfinder,
            "COMMANDER RAYA  //  SECTOR " + lvl.id + " - " + lvl.name,
            rayaSub,
            rayaWav,
            false
        });
        inGameCine_.beats.push_back(CineBeat{
            8.6f, glm::mix(villageTarget, heroTarget, 0.65f), heroTarget,
            126.0f, 165.0f, heroYaw - 14.0f, heroYaw, 18.0f, 24.0f,
            story::Speaker::KAI0,
            "UNIT KAI-0  //  GEO-CORE ONLINE",
            kaiSub,
            kaiWav,
            false
        });
    }

    inGameCine_.duration = 0.0f;
    for (const auto& b : inGameCine_.beats) inGameCine_.duration += b.duration;
    const auto& b0 = inGameCine_.beats.front();
    inGameCine_.activeBeat = 0;
    inGameCine_.beatElapsed = 0.0f;
    inGameCine_.startedPlayback = false;
    inGameCine_.beatLeadFxFired = false;
    inGameCine_.beatVoiceStarted = false;
    inGameCine_.beatVoiceSawActive = false;
    inGameCine_.beatPostVoiceHold = 0.0f;
    inGameCine_.speaker = b0.speaker;
    inGameCine_.speakerTag = b0.speakerTag;
    inGameCine_.subtitle = b0.subtitle;
    inGameCine_.isHostile = b0.isHostile;
    camera_.SetCinematicLook(b0.startTarget, b0.startDist, b0.startYaw, b0.startPitch, 0.0f);
}

void App::StartHelioBossCinematic(const glm::vec2& bossPosXZ, bool isHeadless, bool forceDemo) {
    if (isHeadless && !forceDemo) return;
    ClearInteractiveDragState();
    if (scoutPovActive_) {
        scoutPovActive_ = false;
        renderConfig_.scoutPovActive = false;
        helioCamera_.SetScoutMode(false);
    }

    inGameCine_ = InGameCinematic{};
    inGameCine_.active = true;
    inGameCine_.kind = 2;
    inGameCine_.returnTarget = helioCamera_.Target();
    inGameCine_.returnDist = helioCamera_.Distance();
    inGameCine_.returnYaw = helioCamera_.YawDeg();
    inGameCine_.returnPitch = helioCamera_.PitchDeg();

    glm::vec3 bTgt(bossPosXZ.x, 5.2f, bossPosXZ.y);
    float baseYaw = glm::degrees(std::atan2(-bossPosXZ.x, -bossPosXZ.y));

    inGameCine_.beats.push_back(CineBeat{
        10.5f, glm::mix(glm::vec3(0.0f, 3.2f, 0.0f), bTgt, 0.72f), bTgt,
        48.0f, 29.0f, baseYaw - 34.0f, baseYaw + 20.0f, 19.0f, 11.5f,
        story::Speaker::AEGIS,
        "A.E.G.I.S.  //  FLAGSHIP DIRECTIVE",
        "\"Eclipse Sovereign online. Adaptive chromatic shields engaged. Target their prisms... and extinguish the Solar Heart.\"",
        "cine_boss_b0.wav",
        true
    });
    inGameCine_.beats.push_back(CineBeat{
        9.0f, bTgt, glm::mix(bTgt, glm::vec3(0.0f, 2.5f, 0.0f), 0.55f),
        32.0f, 68.0f, baseYaw + 22.0f, baseYaw + 56.0f, 13.5f, 28.0f,
        story::Speaker::LUX7,
        "LUX-7  //  PRISM FOUNDRY",
        "\"Watch its shield color, partner! Match your RGB lasers to its active weakness... and brace your mirrors for disruption waves!\"",
        "cine_boss_b1.wav",
        false
    });

    inGameCine_.duration = 0.0f;
    for (const auto& b : inGameCine_.beats) inGameCine_.duration += b.duration;
    const auto& b0 = inGameCine_.beats.front();
    inGameCine_.activeBeat = 0;
    inGameCine_.beatElapsed = 0.0f;
    inGameCine_.startedPlayback = false;
    inGameCine_.beatLeadFxFired = false;
    inGameCine_.beatVoiceStarted = false;
    inGameCine_.beatVoiceSawActive = false;
    inGameCine_.beatPostVoiceHold = 0.0f;
    inGameCine_.speaker = b0.speaker;
    inGameCine_.speakerTag = b0.speakerTag;
    inGameCine_.subtitle = b0.subtitle;
    inGameCine_.isHostile = b0.isHostile;
    helioCamera_.SetCinematicLook(b0.startTarget, b0.startDist, b0.startYaw, b0.startPitch, 0.0f);
}

void App::EndInGameCinematic(bool restoreCamera) {
    if (!inGameCine_.active) return;
    int k = inGameCine_.kind;
    inGameCine_.active = false;
    if (k == 1) {
        renderConfig_.eruptionRate = 0.0f;
    }
    if (!isHeadless_) audio_.StopVoice();
    if (restoreCamera) {
        if (k == 1) {
            camera_.FlyTo(inGameCine_.returnTarget, inGameCine_.returnDist, inGameCine_.returnYaw, inGameCine_.returnPitch, 0.55f);
        } else if (k == 2) {
            helioCamera_.FlyTo(inGameCine_.returnTarget, inGameCine_.returnDist, inGameCine_.returnYaw, inGameCine_.returnPitch, 0.65f);
        }
    }
}

void App::StepInGameCinematic(float dt) {
    if (!inGameCine_.active || inGameCine_.beats.empty()) {
        inGameCine_.active = false;
        return;
    }
    const float cdt = std::clamp(dt, 0.0f, 0.05f);

    // Wait cleanly until any full-screen Story Cutscene or Visor Boot clears so Beat 0 is NEVER occluded!
    if (cutsceneUi_.IsCutsceneOpen() || (visorActive_ && renderConfig_.visorOpen < 0.90f)) {
        const auto& b0 = inGameCine_.beats.front();
        if (inGameCine_.kind == 1) camera_.SetCinematicLook(b0.startTarget, b0.startDist, b0.startYaw, b0.startPitch, cdt);
        else if (inGameCine_.kind == 2) helioCamera_.SetCinematicLook(b0.startTarget, b0.startDist, b0.startYaw, b0.startPitch, cdt);
        return;
    }

    const int beatCount = static_cast<int>(inGameCine_.beats.size());
    inGameCine_.activeBeat = std::clamp(inGameCine_.activeBeat, 0, beatCount - 1);
    const auto& b = inGameCine_.beats[static_cast<size_t>(inGameCine_.activeBeat)];

    // 1. Trigger entrance sound/shake on beat entry (0.38s BEFORE voice so booms never clip first syllable!)
    if (!inGameCine_.beatLeadFxFired) {
        inGameCine_.beatLeadFxFired = true;
        inGameCine_.startedPlayback = true;
        if (!isHeadless_) {
            if (b.isHostile || (inGameCine_.kind == 2 && inGameCine_.activeBeat == 0)) {
                audio_.TriggerImpactBoom();
                if (inGameCine_.kind == 1) camera_.AddTrauma(0.32f);
                else if (inGameCine_.kind == 2) helioCamera_.AddTrauma(0.34f);
            } else {
                audio_.TriggerCommBeep(false);
            }
        }
    }

    inGameCine_.beatElapsed += cdt;
    inGameCine_.elapsed += cdt;

    // 2. Start voiceover after clean 0.38s dramatic lead-in
    constexpr float kLeadInSec = 0.38f;
    if (!inGameCine_.beatVoiceStarted && inGameCine_.beatElapsed >= kLeadInSec) {
        inGameCine_.beatVoiceStarted = true;
        if (!isHeadless_ && audio_.IsRunning()) {
            if (!b.voiceWav.empty()) {
                audio_.PlayVoiceWav(b.voiceWav);
            } else {
                audio_.StopVoice();
            }
        }
    }

    // Keep destructive lava eruption OFF during intro cutscene so no fire/magma ambushes the village before player control!
    if (inGameCine_.kind == 1) {
        renderConfig_.eruptionRate = 0.0f;
    }

    // 3. Determine camera progress & strict audio-driven beat completion
    float expectedBeatDur = std::max(b.duration, 2.5f);
    if (!isHeadless_ && audio_.IsRunning() && inGameCine_.beatVoiceStarted && audio_.VoiceDurationSec() > 0.5f) {
        expectedBeatDur = std::max(expectedBeatDur, kLeadInSec + audio_.VoiceDurationSec() + 0.85f);
    }
    float bt = std::clamp(inGameCine_.beatElapsed / expectedBeatDur, 0.0f, 1.0f);
    float s = bt * bt * (3.0f - 2.0f * bt);
    glm::vec3 tgt = glm::mix(b.startTarget, b.endTarget, s);
    float dist = b.startDist + (b.endDist - b.startDist) * s;
    float dyaw = std::remainder(b.endYaw - b.startYaw, 360.0f);
    float yaw = b.startYaw + dyaw * s;
    float pitch = b.startPitch + (b.endPitch - b.startPitch) * s;
    if (inGameCine_.kind == 1) {
        camera_.SetCinematicLook(tgt, dist, yaw, pitch, cdt);
    } else if (inGameCine_.kind == 2) {
        helioCamera_.SetCinematicLook(tgt, dist, yaw, pitch, cdt);
    }

    bool beatDone = false;
    if (!isHeadless_ && audio_.IsRunning() && !b.voiceWav.empty()) {
        if (audio_.IsVoicePlaying()) {
            inGameCine_.beatVoiceSawActive = true;
            inGameCine_.beatPostVoiceHold = 0.0f;
        } else if (inGameCine_.beatVoiceStarted && (inGameCine_.beatVoiceSawActive || inGameCine_.beatElapsed > 1.8f)) {
            inGameCine_.beatPostVoiceHold += cdt;
            // Hold 0.85s breathing room after the last word before smoothly switching speaker
            if (inGameCine_.beatPostVoiceHold >= 0.85f) {
                beatDone = true;
            }
        }
        // Hard safety cap so a broken file can never stall the cutscene forever
        if (inGameCine_.beatElapsed >= 16.5f) beatDone = true;
    } else {
        if (inGameCine_.beatElapsed >= b.duration) beatDone = true;
    }

    if (beatDone) {
        if (inGameCine_.activeBeat + 1 < beatCount) {
            ++inGameCine_.activeBeat;
            inGameCine_.beatElapsed = 0.0f;
            inGameCine_.beatLeadFxFired = false;
            inGameCine_.beatVoiceStarted = false;
            inGameCine_.beatVoiceSawActive = false;
            inGameCine_.beatPostVoiceHold = 0.0f;
            const auto& nb = inGameCine_.beats[static_cast<size_t>(inGameCine_.activeBeat)];
            inGameCine_.speaker = nb.speaker;
            inGameCine_.speakerTag = nb.speakerTag;
            inGameCine_.subtitle = nb.subtitle;
            inGameCine_.isHostile = nb.isHostile;
        } else {
            EndInGameCinematic(true);
        }
    }
}

void App::BeginStoryCutscene(int cutsceneId, int postAction, bool isArchiveReplay) {
    ClearInteractiveDragState();
    audio_.StopVoice();
    lastVoicedCutsceneId_ = -1;
    lastVoicedSlideIdx_ = -1;
    cutscenePreparedShotId_ = -1;
    pendingPostCutsceneAction_ = postAction;
    if (!cutsceneSavedCfgValid_) {
        cutsceneSavedCfg_ = renderConfig_;
        cutsceneSavedCfgValid_ = true;
    }
    // Keep cutscene view crisp (clean visor, final-lit mode, no leftover glitch)
    renderConfig_.visorOpen = 1.0f;
    renderConfig_.visorGlitch = 0.0f;
    renderConfig_.debugView = DebugViewMode::FinalLit;
    renderConfig_.wireframe = false;
    cutsceneUi_.StartCutscene(cutsceneId, isArchiveReplay);
}

void App::PrepareLiveCutsceneShot(int shotId, story::CutsceneStage stage) {
    if (cutscenePreparedShotId_ == shotId) return;
    cutscenePreparedShotId_ = shotId;
    helioRenderer_.ClearParticles();

    if (stage == story::CutsceneStage::OrbitalFoundry) {
        cutsceneCamera_.SetPanBounds(180.0f);
        cutsceneCamera_.SetScoutMode(false);
        if (shotId == 0) {
            // Prologue Beat 0 (Raya): Peaceful sunlit Foundry ring suspended above Planet Veridia
            cutsceneHelioSim_.Initialize(0, true);
            cutsceneHelioSim_.SetSunAngleDeg(32.0f);
            cutsceneHelioSim_.StepTick(0.016f);
        } else if (shotId == 3) {
            // Act II Twist Beat 0 (A.E.G.I.S.): Solar Lance superheated over Foundry aimed downward at Veridia!
            cutsceneHelioSim_.Initialize(1, true);
            cutsceneHelioSim_.SetSunAngleDeg(-28.0f);
            cutsceneHelioSim_.TriggerSolarFlare();
            cutsceneHelioSim_.TriggerOrbitalStrike(glm::vec2(0.0f, -6.0f));
            cutsceneHelioSim_.StepTick(0.016f);
            SpawnHelioAbilityBurst(helioRenderer_, glm::vec2(0.0f, -6.0f), glm::vec3(1.0f, 0.36f, 0.14f), 16.0f);
        } else if (shotId == 5) {
            // Orbital Front Beat 0 (LUX-7): Sunlit Foundry ring & Solar Heart with starter optical array
            cutsceneHelioSim_.Initialize(0, true);
            cutsceneHelioSim_.SetSunAngleDeg(18.0f);
            cutsceneHelioSim_.StartNextWave();
            for (int k = 0; k < 24; ++k) cutsceneHelioSim_.StepTick(0.016f);
        } else if (shotId == 6) {
            // Orbital Front Beat 1 (LUX-7): Live RGB Dispersion Prisms & Alchemy beams blazing!
            cutsceneHelioSim_.SpawnShowcaseBossRig();
            cutsceneHelioSim_.TriggerSolarFlare();
            for (int k = 0; k < 20; ++k) {
                auto o = cutsceneHelioSim_.StepTick(0.016f);
                helioRenderer_.SpawnParticles(o.particles);
                helioRenderer_.StepParticles(0.016f);
            }
        } else if (shotId == 7 || shotId == 8) {
            // Climax Beats 0 & 1: Eclipse Sovereign dreadnought + Pentaprism RGB crossfire!
            cutsceneHelioSim_.SpawnShowcaseBossRig();
            cutsceneHelioSim_.TriggerSolarFlare();
            for (int k = 0; k < 18; ++k) {
                auto o = cutsceneHelioSim_.StepTick(0.016f);
                helioRenderer_.SpawnParticles(o.particles);
                helioRenderer_.StepParticles(0.016f);
            }
        } else {
            // Epilogue Beat 1 (LUX-7): Serene golden high-orbit Prism Foundry warming Veridia peacefully
            cutsceneHelioSim_.Initialize(0, true);
            cutsceneHelioSim_.SetSunAngleDeg(48.0f);
            cutsceneHelioSim_.StepTick(0.016f);
        }
    } else {
        // SurfaceVeridia shots use live SceneRenderer with choreographed lighting & atmospheric mood!
        cutsceneCamera_.SetScoutMode(false);
        renderConfig_.stillWaterTimer = 0.0f;
        renderConfig_.eruptionRate = 0.0f;
        renderConfig_.rainRate = 0.0f;
        renderConfig_.lightningFlash = 0.0f;
        if (shotId == 1) {
            // Prologue Beat 1 (A.E.G.I.S.): Ominous crimson dusk over Veridia's volcanic peak
            renderConfig_.sunAzimuthDeg = 64.0f;
            renderConfig_.sunElevationDeg = 7.5f;
        } else if (shotId == 2) {
            // Prologue Beat 2 (KAI-0): Golden-emerald hero reveal of player's customized 3D KAI-0 Geo-Core
            renderConfig_.sunAzimuthDeg = 42.0f;
            renderConfig_.sunElevationDeg = 22.0f;
        } else if (shotId == 4) {
            // Act II Twist Beat 1 (Raya): Storm-lit night over twin calderas with rain & lightning!
            renderConfig_.sunAzimuthDeg = 52.0f;
            renderConfig_.sunElevationDeg = -8.5f;
            renderConfig_.rainRate = 0.28f;
            renderConfig_.lightningFlash = 0.65f;
        } else {
            // Epilogue Beat 0 (KAI-0): Warm golden sunrise over tranquil Veridia valleys & lagoon
            renderConfig_.sunAzimuthDeg = 38.0f;
            renderConfig_.sunElevationDeg = 18.0f;
        }
    }
}

void App::RenderLiveStoryCutscene(float cdt, int fbW, int fbH, bool isHeadless, story::CutsceneActions& outAct) {
    const auto& spec = story::StoryManager::GetCutscene(cutsceneUi_.CurrentCutsceneId());
    if (spec.slides.empty()) {
        cutsceneUi_.CloseCutscene(false);
        outAct.finished = true;
        return;
    }
    const int safeIdx = std::clamp(cutsceneUi_.CurrentSlideIdx(), 0, static_cast<int>(spec.slides.size()) - 1);
    const auto& slide = spec.slides[static_cast<size_t>(safeIdx)];

    PrepareLiveCutsceneShot(slide.shotId, slide.stage);

    // Synchronize real spoken voiceover WAVs after clean 0.36s visual cross-dissolve lead-in!
    if (!isHeadless && !cutsceneUi_.IsShowingDecision()) {
        const int cid = cutsceneUi_.CurrentCutsceneId();
        const int sid = safeIdx;
        if (!cutsceneUi_.VoiceTriggeredForSlide() && cutsceneUi_.SlideElapsed() >= 0.36f) {
            cutsceneUi_.MarkSlideVoiceStarted();
            lastVoicedCutsceneId_ = cid;
            lastVoicedSlideIdx_ = sid;
            std::string wav = "cut_" + std::to_string(cid) + "_s" + std::to_string(sid) + ".wav";
            if (slide.speaker == story::Speaker::AEGIS) {
                audio_.TriggerCommBeep(true);
            }
            audio_.PlayVoiceWav(wav);
        }
    } else if (cutsceneUi_.IsShowingDecision() && lastVoicedCutsceneId_ != -1) {
        lastVoicedCutsceneId_ = -1;
        lastVoicedSlideIdx_ = -1;
        audio_.StopVoice();
    }

    const float t = cutsceneUi_.SlideElapsed();
    const float u = std::clamp(t / 13.5f, 0.0f, 1.0f);
    const float ease = u * u * (3.0f - 2.0f * u);
    const float rScale = std::clamp(renderConfig_.renderScale, 0.50f, 1.0f);
    const int rw = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbW) * rScale)));
    const int rh = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbH) * rScale)));

    if (slide.stage == story::CutsceneStage::OrbitalFoundry) {
        // Gentle slow-motion 3D orbital animation so beams, planet, particles, and ships glide smoothly!
        auto cOut = cutsceneHelioSim_.StepTick(cdt * ((slide.shotId >= 6 && slide.shotId <= 8) ? 0.32f : 0.22f), -1, true);
        helioRenderer_.SpawnParticles(cOut.particles);
        helioRenderer_.StepParticles(cdt * 0.75f);

        glm::vec3 camTgt(0.0f, 2.5f, 0.0f);
        float dist = 112.0f, yaw = 24.0f, pitch = 30.0f;
        if (slide.shotId == 0) {
            // Sweeping orbital establish over Planet Veridia & Prism Foundry
            camTgt = glm::mix(glm::vec3(-6.0f, 3.0f, -8.0f), glm::vec3(4.0f, 2.0f, 4.0f), ease);
            dist  = glm::mix(124.0f, 94.0f, ease);
            yaw   = glm::mix(16.0f, 54.0f, ease);
            pitch = glm::mix(30.0f, 20.0f, ease);
        } else if (slide.shotId == 3) {
            // A.E.G.I.S. Solar Lance firing into Veridia's crust
            camTgt = glm::vec3(0.0f, 4.0f, -4.0f);
            dist  = glm::mix(92.0f, 132.0f, ease);
            yaw   = glm::mix(38.0f, 84.0f, ease);
            pitch = glm::mix(46.0f, 30.0f, ease);
        } else if (slide.shotId == 5) {
            // LUX-7 hijacking Foundry emitter ring
            camTgt = glm::mix(glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(4.0f, 3.0f, -4.0f), ease);
            dist  = glm::mix(118.0f, 82.0f, ease);
            yaw   = glm::mix(-22.0f, 38.0f, ease);
            pitch = glm::mix(34.0f, 22.0f, ease);
        } else if (slide.shotId == 6) {
            // Live RGB Dispersion Prism & cross-beam Alchemy sweep
            camTgt = glm::vec3(0.0f, 2.5f, 0.0f);
            dist  = glm::mix(76.0f, 98.0f, ease);
            yaw   = glm::mix(54.0f, 122.0f, ease);
            pitch = glm::mix(26.0f, 40.0f, ease);
        } else if (slide.shotId == 7) {
            // Menacing close dolly around the Eclipse Sovereign dreadnought!
            glm::vec3 bPos(0.0f, 5.2f, -34.0f);
            if (const auto* boss = cutsceneHelioSim_.ActiveBoss()) {
                bPos = glm::vec3(boss->posXZ.x, 5.4f, boss->posXZ.y);
            }
            float bYaw = glm::degrees(std::atan2(-bPos.x, -bPos.z));
            camTgt = glm::mix(bPos * 0.65f, bPos, ease);
            dist  = glm::mix(74.0f, 42.0f, ease);
            yaw   = glm::mix(bYaw - 32.0f, bYaw + 22.0f, ease);
            pitch = glm::mix(22.0f, 12.0f, ease);
        } else if (slide.shotId == 8) {
            // Wide tactical pullback showing RGB lasers converging on Sovereign
            glm::vec3 bPos(0.0f, 4.2f, -30.0f);
            if (const auto* boss = cutsceneHelioSim_.ActiveBoss()) {
                bPos = glm::vec3(boss->posXZ.x, 4.5f, boss->posXZ.y);
            }
            float bYaw = glm::degrees(std::atan2(-bPos.x, -bPos.z));
            camTgt = glm::mix(bPos, glm::vec3(0.0f, 2.5f, 0.0f), ease);
            dist  = glm::mix(54.0f, 122.0f, ease);
            yaw   = glm::mix(bYaw + 22.0f, bYaw + 74.0f, ease);
            pitch = glm::mix(16.0f, 36.0f, ease);
        } else {
            // Epilogue Beat 1 (shotId 10): Peaceful high-orbit Prism Foundry warming Veridia
            camTgt = glm::vec3(0.0f, 3.0f, 0.0f);
            dist  = glm::mix(104.0f, 148.0f, ease);
            yaw   = glm::mix(138.0f, 198.0f, ease);
            pitch = glm::mix(26.0f, 16.0f, ease);
        }

        helioRenderer_.Resize(rw, rh);
        renderer_.PostFx().Resize(rw, rh);
        cutsceneCamera_.SetViewport(fbW, fbH);
        cutsceneCamera_.SetCinematicLook(camTgt, dist, yaw, pitch, cdt);
        helioRenderer_.RenderFrame(cutsceneHelioSim_, cutsceneCamera_, renderConfig_, timeStep_.SimTime(), shaders_, renderer_.PostFx(), nullptr);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fbW, fbH);
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.02f, 0.03f, 0.05f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        helioRenderer_.BlitLdrToSwapchain(fbW, fbH);
    } else {
        // Live SurfaceVeridia 3D Cutscene Shot (SceneRenderer + atmospheric lightning + customized KAI-0 Geo-Core!)
        const auto& hf = renderer_.Heightfield();
        glm::vec3 vPos = hf.stats.villageSpot;
        glm::vec3 cPos = hf.stats.calderaCenter;
        glm::vec2 toCal(cPos.x - vPos.x, cPos.z - vPos.z);
        float heroYaw = (glm::length(toCal) > 1.0f) ? glm::degrees(std::atan2(-toCal.x, -toCal.y)) : 22.0f;

        glm::vec3 camTgt(0.0f, 14.0f, 0.0f);
        float dist = 175.0f, yaw = heroYaw, pitch = 20.0f;
        bool showKaiOrb = false;
        glm::vec3 kaiPos(0.0f, 44.0f, 0.0f);
        float kaiScale = 2.4f;

        if (slide.shotId == 1) {
            // A.E.G.I.S. Purge Protocol: ominous push-in toward Veridia's volcanic caldera at dusk
            glm::vec3 calTgt(cPos.x, std::max(cPos.y, 24.0f) + 6.0f, cPos.z);
            camTgt = glm::mix(glm::mix(vPos, calTgt, 0.35f), calTgt, ease);
            dist  = glm::mix(225.0f, 138.0f, ease);
            yaw   = glm::mix(heroYaw + 32.0f, heroYaw - 12.0f, ease);
            pitch = glm::mix(14.0f, 22.0f, ease);
        } else if (slide.shotId == 2) {
            // KAI-0 Defection: dramatic close orbit around the player's customized 3D KAI-0 Geo-Core hovering above Veridia!
            float gh = std::max(hf.SampleHeight(vPos.x, vPos.z), renderer_.Fluid().SeaLevel());
            kaiPos = glm::vec3(vPos.x, gh + 32.0f + std::sin(t * 2.1f) * 0.9f, vPos.z);
            showKaiOrb = true;
            kaiScale = 2.55f;
            camTgt = kaiPos;
            dist  = glm::mix(28.0f, 15.0f, ease);
            yaw   = glm::mix(heroYaw - 42.0f, heroYaw + 26.0f, ease);
            pitch = glm::mix(7.0f, 14.0f, ease);
        } else if (slide.shotId == 4) {
            // Act II Twist Beat 1 (Raya): Storm-lit night over twin calderas with periodic lightning!
            if (renderConfig_.lightningFlash > 0.0f) {
                renderConfig_.lightningFlash = std::max(0.0f, renderConfig_.lightningFlash - cdt * 1.9f);
            }
            if (std::fmod(t, 4.2f) < cdt * 1.2f && t > 0.5f) {
                renderConfig_.lightningFlash = 1.05f;
                renderConfig_.lightningAzimuth = t * 1.7f;
                if (!isHeadless) audio_.TriggerThunder();
            }
            glm::vec3 mid = glm::mix(vPos, cPos, 0.48f);
            mid.y = std::max(mid.y, 16.0f);
            camTgt = glm::mix(vPos + glm::vec3(0.0f, 10.0f, 0.0f), mid, ease);
            dist  = glm::mix(190.0f, 128.0f, ease);
            yaw   = glm::mix(heroYaw + 18.0f, heroYaw - 30.0f, ease);
            pitch = glm::mix(22.0f, 14.0f, ease);
        } else {
            // Epilogue Beat 0 (shotId 9): Golden sunrise panoramic sweep over peaceful Veridia & KAI-0!
            float gh = std::max(hf.SampleHeight(vPos.x, vPos.z), renderer_.Fluid().SeaLevel());
            kaiPos = glm::vec3(vPos.x + 12.0f, gh + 22.0f + std::sin(t * 1.8f) * 0.7f, vPos.z - 8.0f);
            showKaiOrb = true;
            kaiScale = 2.0f;
            camTgt = glm::mix(glm::vec3(vPos.x, gh + 10.0f, vPos.z), glm::vec3(0.0f, 16.0f, 0.0f), ease);
            dist  = glm::mix(155.0f, 225.0f, ease);
            yaw   = glm::mix(heroYaw - 24.0f, heroYaw + 38.0f, ease);
            pitch = glm::mix(16.0f, 26.0f, ease);
        }

        renderer_.Resize(rw, rh);
        cutsceneCamera_.SetViewport(fbW, fbH);
        cutsceneCamera_.SetCinematicLook(camTgt, dist, yaw, pitch, cdt);

        game::BreathState previewBs{};
        previewBs.carried = game::BreathMaterial::None;
        previewBs.fill = 0.0f;
        previewBs.radius = 0.0f;
        std::array<glm::vec3, 16> emptyRib{};
        renderer_.SetBreathVisual(showKaiOrb, previewBs, kaiPos, kaiScale, emptyRib);

        profiler_.BeginFrame();
        renderer_.RenderFrame(cutsceneCamera_, renderConfig_, timeStep_.SimTime(), shaders_, profiler_);
        profiler_.EndFrame();

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fbW, fbH);
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.03f, 0.04f, 0.06f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        renderer_.BlitLdrToSwapchain(fbW, fbH);
    }

    // Update music bed gently during cutscene (no loud ocean/combat SFX over dialogue!)
    if (audio_.IsRunning()) {
        audio::AudioTelemetry at;
        at.musicMode = (slide.stage == story::CutsceneStage::OrbitalFoundry) ? 2 : 1;
        at.surfIntensity = (slide.stage == story::CutsceneStage::SurfaceVeridia) ? 0.25f : 0.0f;
        at.lavaIntensity = (slide.shotId == 1 || slide.shotId == 4) ? 0.30f : 0.0f;
        at.rainIntensity = (slide.shotId == 4) ? 0.35f : 0.0f;
        at.combatIntensity = (slide.speaker == story::Speaker::AEGIS || slide.shotId == 7 || slide.shotId == 8) ? 0.55f : 0.12f;
        at.musicVolume = renderConfig_.musicVolume;
        at.masterVolume = renderConfig_.audioMuted ? 0.0f : renderConfig_.masterVolume;
        audio_.UpdateTelemetry(at);
    }

    // Draw sleek Live-3D Widescreen Cutscene Overlay (letterbox, minimal comms waveform, synced subtitles!)
    inspector_.BeginFrame();
    outAct = cutsceneUi_.DrawCutscene(cdt, inspector_.Fonts(), story_.State(), BuildCutsceneAudioState());
    {
        auto pend = cutsceneUi_.ConsumePendingActions();
        outAct.finished |= pend.finished;
        outAct.skipped  |= pend.skipped;
    }
    inspector_.EndFrame();
}

void App::FinishStoryCutscene(const story::CutsceneActions& cutAct, bool isHeadless) {
    const int finishedId = cutsceneUi_.CurrentCutsceneId();
    const bool wasArchive = cutsceneUi_.IsArchiveReplay();
    const int postAction = pendingPostCutsceneAction_;
    pendingPostCutsceneAction_ = 0;
    lastVoicedCutsceneId_ = -1;
    lastVoicedSlideIdx_ = -1;
    cutscenePreparedShotId_ = -1;
    audio_.StopVoice();

    if (cutsceneSavedCfgValid_) {
        renderConfig_.sunAzimuthDeg   = cutsceneSavedCfg_.sunAzimuthDeg;
        renderConfig_.sunElevationDeg = cutsceneSavedCfg_.sunElevationDeg;
        renderConfig_.eruptionRate    = cutsceneSavedCfg_.eruptionRate;
        renderConfig_.rainRate        = cutsceneSavedCfg_.rainRate;
        renderConfig_.lightningFlash  = 0.0f;
        renderConfig_.visorOpen       = 1.0f;
        renderConfig_.visorGlitch     = 0.0f;
        renderConfig_.debugView       = cutsceneSavedCfg_.debugView;
        renderConfig_.wireframe       = cutsceneSavedCfg_.wireframe;
        cutsceneSavedCfgValid_ = false;
    }

    // Apply Command Decision ONCE (never double-stack if player kept the same directive!)
    if (!wasArchive && cutAct.decisionAct == 1 && cutAct.decisionChoice > 0) {
        const int prev = story_.State().act1Choice;
        story_.State().act1Choice = cutAct.decisionChoice;
        if (!isHeadless) story_.State().Save();
        if (prev != cutAct.decisionChoice) {
            if (activeExp_ == ActiveExperience::Primordia && cutAct.decisionChoice == 1 && postAction != 1 && postAction != 5) {
                director_.GrantBonusPowerCharge(2, 1);
                director_.GrantBonusPowerCharge(3, 1);
            } else if (activeExp_ == ActiveExperience::Helioclast && cutAct.decisionChoice == 2 && postAction != 2 && postAction != 3) {
                helioSim_.ApplyStoryLoadout(120, 0.0f, 1.0f, 1.15f, 1.0f);
            }
        }
        audio_.TriggerChime(false);
    } else if (!wasArchive && cutAct.decisionAct == 2 && cutAct.decisionChoice > 0) {
        const int prev = story_.State().act2Choice;
        story_.State().act2Choice = cutAct.decisionChoice;
        if (!isHeadless) story_.State().Save();
        if (prev != cutAct.decisionChoice) {
            if (activeExp_ == ActiveExperience::Primordia && cutAct.decisionChoice == 1) {
                director_.GrantBonusPowerCharge(0, 1);
                director_.GrantBonusPowerCharge(1, 1);
            } else if (activeExp_ == ActiveExperience::Helioclast && cutAct.decisionChoice == 2) {
                helioSim_.ApplyStoryLoadout(0, 25.0f, 1.0f, 1.0f, 0.82f);
            }
        }
        audio_.TriggerChime(false);
    }

    if (!wasArchive && finishedId == 0 && !story_.State().prologueSeen) {
        story_.State().prologueSeen = true;
        if (!isHeadless) story_.State().Save();
    }

    if (postAction == 1) {
        // Prologue finished -> Launch Act I PRIMORDIA L01 with brisk touchdown (no repeated defection speech!)
        LaunchPrimordiaSector("L01", isHeadless, true);
    } else if (postAction == 2) {
        // Act II Twist finished -> Chain into Orbital Front Cutscene 2 (if unseen), then deploy HELIOCLAST!
        if (!isHeadless && !story_.State().orbitalIntroSeen) {
            story_.State().orbitalIntroSeen = true;
            story_.State().Save();
            BeginStoryCutscene(2, 3, false);
        } else {
            LaunchHelioclastSession(0, false, false, false, isHeadless, false);
        }
    } else if (postAction == 3) {
        // Orbital Front Cutscene 2 finished -> Deploy into HELIOCLAST Arena 0 with Visor Awakening!
        LaunchHelioclastSession(0, false, false, false, isHeadless, false);
    } else if (postAction == 4) {
        // Climax Cutscene 3 (Eclipse Sovereign) finished -> Live 3D Boss Entrance flyover!
        if (const auto* boss = helioSim_.ActiveBoss()) {
            StartHelioBossCinematic(boss->posXZ, isHeadless, false);
        }
    } else if (postAction == 5) {
        // Act II Twist finished upon jumping directly into L06 -> now run L06 Visor + 3D Sector Intro cleanly!
        TriggerVisorAwakening(("SECTOR " + director_.ActiveLevel().id + " // " + director_.ActiveLevel().name).c_str(), isHeadless);
        StartPrimordiaIntroCinematic(isHeadless, false, false);
    }
}

void App::LaunchPrimordiaSector(const std::string& levelId, bool isHeadless, bool briskPostPrologue) {
    ResetTransientSessionState();
    hangPreviewWasPrim_ = false;
    renderConfig_.inspectorOpen = false;
    activeExp_ = ActiveExperience::Primordia;
    LoadLevelAndRebuild(levelId, false, 0);
    ApplyPrimordiaStoryPerks(isHeadless);
    director_.Tutorial().guidedActive = (!isHeadless && levelId == "L01");
    director_.Tutorial().guidedStep = 0;
    FocusCameraOnLevelStart();
    renderConfig_.sunAzimuthDeg = director_.ActiveLevel().sunAzimuthStart;
    renderConfig_.sunElevationDeg = director_.ActiveLevel().sunElevationStart;

    if (!isHeadless && levelId == "L06" && !story_.State().act2TwistSeen) {
        // Play Act II Twist FIRST; defer L06 Visor + 3D Briefing until Cutscene 1 closes (zero overlay collision!)
        story_.State().act2TwistSeen = true;
        story_.State().Save();
        BeginStoryCutscene(1, 5, false);
    } else {
        TriggerVisorAwakening(("SECTOR " + levelId + " // " + director_.ActiveLevel().name).c_str(), isHeadless);
        StartPrimordiaIntroCinematic(isHeadless, false, briskPostPrologue);
    }
    audio_.TriggerChime(true);
}

void App::LaunchHelioclastSession(
    int arena,
    bool sandbox,
    bool bossShowcase,
    bool aiArena,
    bool isHeadless,
    bool playOrbitalIntroIfUnseen) {
    FlushProfileStats(false);
    ResetTransientSessionState();
    hangPreviewWasPrim_ = false;
    renderConfig_.inspectorOpen = false;
    helioRecordedBosses_ = 0;
    helioSessionDirty_ = !sandbox && !bossShowcase;
    helioRenderer_.ClearParticles();
    if (bossShowcase) {
        helioSim_.SpawnShowcaseBossRig();
        helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 142.0f, 34.0f, 44.0f);
    } else if (aiArena) {
        helioSim_.GenerateAIArena(aiArenaCounter_++, sandbox);
        helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
    } else {
        helioSim_.Initialize(arena, sandbox);
        helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
    }
    ApplyHelioclastStoryPerks(isHeadless);
    activeExp_ = ActiveExperience::Helioclast;

    if (!isHeadless && playOrbitalIntroIfUnseen && !sandbox && !bossShowcase && !story_.State().orbitalIntroSeen) {
        story_.State().orbitalIntroSeen = true;
        story_.State().Save();
        // Play Orbital Front Cutscene 2 FIRST; defer Visor + LUX-7 comm until Cutscene 2 finishes!
        BeginStoryCutscene(2, 3, false);
        return;
    }

    TriggerVisorAwakening("ORBITAL FRONT // PRISM FOUNDRY", isHeadless);
    if (!isHeadless) {
        if (bossShowcase) {
            story_.PushComm(story::Speaker::AEGIS, "A.E.G.I.S. // ECLIPSE SOVEREIGN",
                "Solar Heart shield failure imminent. Rogue unit LUX-7 will be dismantled.", 6.5f, true);
        } else {
            story_.PushComm(story::Speaker::LUX7, "LUX-7 // FOUNDRY LINK ONLINE",
                "Solar emitter locked. Aim Mirrors and split beams with Prisms to hold the orbital lanes!", 6.0f, false);
        }
    }
    audio_.TriggerChime(true);
}

void App::ApplyPrimordiaStoryPerks(bool isHeadless) {
    if (isHeadless) return;
    const auto& st = story_.State();
    const auto war = story::StoryManager::ComputeWarRoom(
        arcadeHub_.Profile().primordiaStars,
        arcadeHub_.Profile().helioBestWave,
        arcadeHub_.Profile().helioBossesDefeated);

    float baseRadius = 20.0f;
    float jellifyMult = 1.0f;
    float repairMult = 1.0f;
    if (st.primModule == 0) {
        baseRadius = 25.0f; // Wide-Aperture Scoop (+25% radius)
    } else if (st.primModule == 1) {
        jellifyMult *= 1.35f; // Cryo-Stabilizer (+35% Cryo-Lock duration)
    } else if (st.primModule == 2) {
        director_.GrantBonusPowerCharge(0, 1); // Seismic Bastion (+1 Petrify & +1 Uplift)
        director_.GrantBonusPowerCharge(2, 1);
    }

    if (st.act1Choice == 1) {
        director_.GrantBonusPowerCharge(2, 1); // Act I: Shield Veridia (+1 Uplift & +1 Cryo-Lock)
        director_.GrantBonusPowerCharge(3, 1);
    }
    if (st.act2Choice == 1) {
        director_.GrantBonusPowerCharge(0, 1); // Act II: Stabilize Mantle (+1 Petrify, +1 Rain, +30% repair)
        director_.GrantBonusPowerCharge(1, 1);
        repairMult *= 1.30f;
    }
    if (war.orbitalCryoBeamUnlocked) jellifyMult *= 1.25f; // Cross-Front Perk from Helioclast

    breath_.SetRadius(baseRadius);
    director_.SetCampaignModifiers(jellifyMult, repairMult);
}

void App::ApplyHelioclastStoryPerks(bool isHeadless) {
    if (isHeadless) return;
    const auto& st = story_.State();
    const auto war = story::StoryManager::ComputeWarRoom(
        arcadeHub_.Profile().primordiaStars,
        arcadeHub_.Profile().helioBestWave,
        arcadeHub_.Profile().helioBossesDefeated);

    int bonusLumens = 0;
    float bonusMaxHp = 0.0f;
    float wattMult = 1.0f;
    float flareMult = 1.0f;
    float cdMult = 1.0f;
    if (st.helioLoadout == 0) {
        wattMult *= 1.12f; // Prism Architect (+12% global laser wattage)
    } else if (st.helioLoadout == 1) {
        bonusLumens += 100; // Overclock Striker (+100 Lumens & -15% CDs)
        cdMult *= 0.85f;
    } else if (st.helioLoadout == 2) {
        bonusMaxHp += 25.0f; // Singularity Tactician (+25 Heart Max HP & +20% Flare duration)
        flareMult *= 1.20f;
    }

    if (st.act1Choice == 2) {
        bonusLumens += 120; // Act I: Overclock Foundry (+120 Lumens & +15% Flare duration)
        flareMult *= 1.15f;
    }
    if (st.act2Choice == 2) {
        bonusMaxHp += 25.0f; // Act II: Arm Orbital Array (+25 Heart Max HP & -18% CDs)
        cdMult *= 0.82f;
    }
    if (war.tectonicCapacitorUnlocked) wattMult *= 1.12f; // Cross-Front Perk from Primordia

    helioSim_.ApplyStoryLoadout(bonusLumens, bonusMaxHp, wattMult, flareMult, cdMult);
}

void App::StepCinematicAtmosphere(float dt, bool isHeadless) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    if (aegisVoiceCooldown_ > 0.0f) {
        aegisVoiceCooldown_ = std::max(0.0f, aegisVoiceCooldown_ - dt);
    }

    // Freeze Visor Boot animation while a Story Cutscene is open so Visor NEVER ticks invisibly underneath!
    if (visorActive_ && !cliVisorOverride_ && !cutsceneUi_.IsCutsceneOpen()) {
        visorTimer_ += dt;
        float t = std::clamp(visorTimer_ / 2.25f, 0.0f, 1.0f);
        renderConfig_.visorOpen = t * t * (3.0f - 2.0f * t);
        renderConfig_.visorGlitch = (t < 0.36f) ? ((1.0f - t / 0.36f) * 0.85f) : 0.0f;
        if (t >= 1.0f) {
            visorActive_ = false;
            renderConfig_.visorOpen = 1.0f;
            renderConfig_.visorGlitch = 0.0f;
        }
    }

    if (!cliLightningOverride_ && renderConfig_.lightningFlash > 0.0f) {
        renderConfig_.lightningFlash = std::max(0.0f, renderConfig_.lightningFlash - dt * 2.45f);
    }

    const bool commsPaused = cutsceneUi_.IsCutsceneOpen() || showHelpModal_ || inGameCine_.active
        || (activeExp_ == ActiveExperience::Primordia && (director_.Mode() == game::GameMode::Paused || timeStep_.IsPaused()))
        || (activeExp_ == ActiveExperience::Helioclast && (helioSim_.Mode() == helioclast::HelioMode::Paused || helioSim_.IsRelicDraftOpen() || timeStep_.IsPaused()));

    if (!isHeadless && !cliLightningOverride_ && !commsPaused) {
        bool stormyPrim = (activeExp_ == ActiveExperience::Primordia
            && director_.Mode() == game::GameMode::Playing
            && (renderer_.Fluid().IsTsunamiActive()
                || renderConfig_.rainRate > 0.12f
                || renderConfig_.sunElevationDeg < -1.0f));
        bool bossHelio = (activeExp_ == ActiveExperience::Helioclast
            && helioSim_.Mode() == helioclast::HelioMode::Playing
            && helioSim_.ActiveBoss() != nullptr);

        if (stormyPrim || bossHelio) {
            lightningCooldown_ -= dt;
            if (lightningCooldown_ <= 0.0f) {
                lightningPhase_ += 2.39996f;
                renderConfig_.lightningAzimuth = std::fmod(lightningPhase_, 6.283185f);
                renderConfig_.lightningFlash = stormyPrim ? 1.18f : 0.58f;
                audio_.TriggerThunder();
                if (stormyPrim) camera_.AddTrauma(0.18f);
                else helioCamera_.AddTrauma(0.14f);
                lightningCooldown_ = stormyPrim
                    ? (4.2f + std::fmod(lightningPhase_ * 1.37f, 3.6f))
                    : (7.5f + std::fmod(lightningPhase_ * 1.13f, 4.0f));
            }
        }
    }

    if (!commsPaused) {
        story_.StepComms(dt);
        if (story_.ConsumeNewCommTrigger()) {
            const auto* msg = story_.ActiveComm();
            audio_.TriggerCommBeep(msg && msg->urgent);
        }
    }
}

void App::MaybeCaptureSequenceFrame(
    const harness::CliOptions& cli,
    int fbW,
    int fbH,
    bool captureBackbuffer,
    std::vector<std::string>& outShots) {
    if (cli.captureSeqStep == 0) return;
    uint64_t tc = timeStep_.TickCount();
    if (tc < cli.captureSeqStart || tc > cli.captureSeqEnd) return;
    if ((tc - cli.captureSeqStart) % cli.captureSeqStep != 0) return;

    char nameBuf[32];
    std::snprintf(nameBuf, sizeof(nameBuf), "frame_%04llu.png", static_cast<unsigned long long>(seqFrameCounter_++));
    std::filesystem::path outPath = std::filesystem::path(cli.outDir) / nameBuf;
    bool ok = false;
    if (captureBackbuffer) {
        ok = harness::CaptureBackbufferToPng(fbW, fbH, outPath);
    } else if (activeExp_ == ActiveExperience::Helioclast) {
        ok = harness::CaptureTextureRgba8ToPng(
            helioRenderer_.LdrTextureId(), helioRenderer_.RenderWidth(), helioRenderer_.RenderHeight(), outPath);
    } else {
        ok = harness::CaptureTextureRgba8ToPng(
            renderer_.LdrTextureId(), renderer_.RenderWidth(), renderer_.RenderHeight(), outPath);
    }
    if (ok) {
        outShots.push_back(outPath.string());
    }
}

void App::LoadLevelAndRebuild(const std::string& levelId, bool useCliSeed, uint64_t overrideSeed) {
    lastIslandFitness_ = sim::IslandFitnessReport{};
    director_.StartLevel(levelId, renderConfig_);
    currentSeed_ = useCliSeed ? overrideSeed : director_.ActiveLevel().seed;
    breath_.Reset();
    renderer_.RebuildIsland(currentSeed_, !renderConfig_.closedBasinMode, director_.ActiveLevel().archetype);
    director_.OnIslandRebuilt(renderer_.Heightfield(), renderConfig_);
    naturePodCooldowns_.assign(renderer_.Heightfield().stats.naturePods.size(), 0.0f);
    renderer_.UpdateAnimatedAgents(
        director_.Villagers().PackedGpuAgents(),
        director_.Villagers().DrawRanges(),
        director_.Villagers().Totems());
}

void App::StartSandboxAndRebuild(sim::IslandArchetype archetype, uint64_t seed) {
    lastIslandFitness_ = sim::IslandFitnessReport{};
    director_.StartSandbox(archetype, seed, renderConfig_);
    currentSeed_ = seed;
    breath_.Reset();
    renderer_.RebuildIsland(currentSeed_, !renderConfig_.closedBasinMode, archetype);
    director_.OnIslandRebuilt(renderer_.Heightfield(), renderConfig_);
    naturePodCooldowns_.assign(renderer_.Heightfield().stats.naturePods.size(), 0.0f);
    renderer_.UpdateAnimatedAgents(
        director_.Villagers().PackedGpuAgents(),
        director_.Villagers().DrawRanges(),
        director_.Villagers().Totems());
}

void App::StartAIIslandAndRebuild(sim::IslandAIStyle style) {
    auto hf = sim::GenerateAIEvolvedIsland(style, currentSeed_ + 313ULL, lastIslandFitness_, 512);
    director_.StartSandbox(lastIslandFitness_.winningArchetype, lastIslandFitness_.winningSeed, renderConfig_);
    currentSeed_ = lastIslandFitness_.winningSeed;
    breath_.Reset();
    renderer_.LoadGeneratedIsland(std::move(hf), !renderConfig_.closedBasinMode);
    director_.OnIslandRebuilt(renderer_.Heightfield(), renderConfig_);
    ApplyPrimordiaStoryPerks(isHeadless_);
    naturePodCooldowns_.assign(renderer_.Heightfield().stats.naturePods.size(), 0.0f);
    renderer_.UpdateAnimatedAgents(
        director_.Villagers().PackedGpuAgents(),
        director_.Villagers().DrawRanges(),
        director_.Villagers().Totems());
    char buf[160];
    std::snprintf(buf, sizeof(buf), "AI evolved '%s' (Fitness %d/100)! Press [B] to inspect Utility-AI tribe!",
                  lastIslandFitness_.styleName.c_str(), lastIslandFitness_.overallScore);
    director_.SetKai(buf, 3);
}

void App::ActivateDemoPreset(int presetNum) {
    if (activeExp_ == ActiveExperience::Helioclast) {
        FlushProfileStats(false);
        helioRenderer_.ClearParticles();
    }
    activeExp_ = ActiveExperience::Primordia;
    renderConfig_.inspectorOpen = false;
    ResetTransientSessionState();
    renderConfig_.debugView = DebugViewMode::FinalLit;
    renderConfig_.enableVolumetrics = true;
    renderConfig_.enableBloom = true;
    renderConfig_.enableIBL = true;
    renderConfig_.enableGTAO = true;
    if (presetNum == 9) {
        // F9: Golden-Hour Volcanic Eruption + Volumetric Sun Shafts (ready to quench with Ocean Water!)
        LoadLevelAndRebuild("L02", false, 0);
        const auto& br = renderer_.Heightfield().stats.breachSpot;
        camera_.SetLookTarget(glm::mix(br, renderer_.Heightfield().stats.villageSpot, 0.45f), 195.0f, 24.0f, 24.0f);
        renderConfig_.sunAzimuthDeg = 56.0f;
        renderConfig_.sunElevationDeg = 15.0f;
        renderConfig_.eruptionRate = 9.0f;
        renderer_.Fluid().QueueLavaDrop(br.x, br.z, 14.0f, 3.2f);
        Logger::Instance().Info("Activated Demo Preset [F9]: Golden-Hour Eruption & Godrays");
    } else if (presetNum == 10) {
        // F10: Nighttime Magma Rivers + Towering Southern Soliton Tsunami!
        LoadLevelAndRebuild("L06", false, 0);
        const auto& br = renderer_.Heightfield().stats.breachSpot;
        camera_.SetLookTarget(glm::vec3(0.0f, 10.0f, 25.0f), 225.0f, 18.0f, 25.0f);
        renderConfig_.sunAzimuthDeg = 52.0f;
        renderConfig_.sunElevationDeg = -11.0f;
        renderConfig_.eruptionRate = 9.5f;
        renderer_.Fluid().QueueLavaDrop(br.x, br.z, 14.0f, 3.4f);
        renderer_.Fluid().TriggerTsunami(3, 12.5f, 240);
        Logger::Instance().Info("Activated Demo Preset [F10]: Night Lava + Soliton Tsunami");
    } else if (presetNum == 11) {
        // F11: Cataclysm Twilight Eruption + Palm Grove Wildfire (cast [2] Rainstorm to quench!)
        LoadLevelAndRebuild("L08", false, 0);
        const auto& br = renderer_.Heightfield().stats.breachSpot;
        const auto& vs = renderer_.Heightfield().stats.villageSpot;
        camera_.SetLookTarget(glm::vec3(10.0f, 10.0f, 14.0f), 205.0f, 26.0f, 26.0f);
        renderConfig_.sunAzimuthDeg = 60.0f;
        renderConfig_.sunElevationDeg = 12.0f;
        renderConfig_.eruptionRate = 8.5f;
        renderer_.Fluid().QueueLavaDrop(br.x, br.z, 13.0f, 3.2f);
        renderer_.Fluid().QueueTotemPower(7, vs.x, vs.z, 26.0f);
        Logger::Instance().Info("Activated Demo Preset [F11]: Elemental Cataclysm & Wildfire");
    }
    director_.Tutorial().guidedActive = false;
}

void App::ApplyOverrideKeyValue(const std::string& k, const std::string& v) {
    try {
        if (k == "quality") {
            if (v == "low" || v == "0") ApplyGraphicsQualityPreset(renderConfig_, GraphicsQuality::Low);
            else if (v == "medium" || v == "med" || v == "1") ApplyGraphicsQualityPreset(renderConfig_, GraphicsQuality::Medium);
            else if (v == "high" || v == "2") ApplyGraphicsQualityPreset(renderConfig_, GraphicsQuality::High);
            else if (v == "ultra" || v == "3") ApplyGraphicsQualityPreset(renderConfig_, GraphicsQuality::Ultra);
        } else if (k == "render.scale") {
            renderConfig_.renderScale = std::clamp(std::stof(v), 0.50f, 1.0f);
        } else if (k == "sun.azimuth") renderConfig_.sunAzimuthDeg = std::stof(v);
        else if (k == "sun.elevation") renderConfig_.sunElevationDeg = std::stof(v);
        else if (k == "sun.intensity") renderConfig_.sunIntensity = std::stof(v);
        else if (k == "exposure") renderConfig_.exposure = std::stof(v);
        else if (k == "csm") renderConfig_.enableCSM = (v == "1" || v == "true" || v == "on");
        else if (k == "ibl") renderConfig_.enableIBL = (v == "1" || v == "true" || v == "on");
        else if (k == "gtao") renderConfig_.enableGTAO = (v == "1" || v == "true" || v == "on");
        else if (k == "bloom") renderConfig_.enableBloom = (v == "1" || v == "true" || v == "on");
        else if (k == "foliage") renderConfig_.enableFoliage = (v == "1" || v == "true" || v == "on");
        else if (k == "water") renderConfig_.enableWater = (v == "1" || v == "true" || v == "on");
        else if (k == "agx") renderConfig_.enableAgX = (v == "1" || v == "true" || v == "on");
        else if (k == "wireframe") renderConfig_.wireframe = (v == "1" || v == "true" || v == "on");
        else if (k == "inspector") renderConfig_.inspectorOpen = (v == "1" || v == "true" || v == "on");
        else if (k == "spring") renderConfig_.springEnabled = (v == "1" || v == "true" || v == "on");
        else if (k == "spring.rate") renderConfig_.springRate = std::stof(v);
        else if (k == "water.closed") renderConfig_.closedBasinMode = (v == "1" || v == "true" || v == "on");
        else if (k == "visor") {
            renderConfig_.visorOpen = std::clamp(std::stof(v), 0.0f, 1.0f);
            cliVisorOverride_ = true;
        } else if (k == "glitch") {
            renderConfig_.visorGlitch = std::clamp(std::stof(v), 0.0f, 1.0f);
            cliVisorOverride_ = true;
        } else if (k == "lightning") {
            renderConfig_.lightningFlash = std::clamp(std::stof(v), 0.0f, 1.5f);
            cliLightningOverride_ = (renderConfig_.lightningFlash > 0.0f);
        } else if (k == "lightning.azimuth") {
            renderConfig_.lightningAzimuth = std::stof(v);
        } else if (k == "core.chassis") {
            renderConfig_.coreChassis = std::clamp(std::stoi(v), 0, 3);
            story_.State().coreChassis = renderConfig_.coreChassis;
        } else if (k == "core.color") {
            renderConfig_.coreColorTheme = std::clamp(std::stoi(v), 0, 3);
            story_.State().coreColorTheme = renderConfig_.coreColorTheme;
        } else if (k == "foundry.theme") {
            renderConfig_.foundryTheme = std::clamp(std::stoi(v), 0, 3);
            story_.State().foundryTheme = renderConfig_.foundryTheme;
        } else if (k == "hub.preview") {
            arcadeHub_.SetHighlightedExperience(std::clamp(std::stoi(v), 0, 1));
        } else if (k == "hud") {
            showGameHud_ = (v == "1" || v == "true" || v == "on");
        } else if (k == "cine.demo") {
            cliCineDemo_ = std::clamp(std::stoi(v), 0, 2);
        } else if (k == "comm.demo") {
            int c = std::stoi(v);
            if (c == 1) {
                story_.PushComm(story::Speaker::AEGIS, "A.E.G.I.S. // PRIORITY OVERRIDE",
                    "Rogue unit KAI-0 detected. Initiating seismic tsunami purge across Veridia.", 12.0f, true);
            } else if (c == 2) {
                story_.PushComm(story::Speaker::KAI0, "KAI-0 // TETHER SEVERED",
                    "Manual override online. Quench the breach into Obsidian before it hits the colony.", 12.0f, false);
            } else if (c == 3) {
                story_.PushComm(story::Speaker::LUX7, "LUX-7 // PRISM FOUNDRY LINK",
                    "Eclipse Sovereign approaching Sector 0. Align Pentaprisms for Thermal-Shock!", 12.0f, true);
            }
        }
    } catch (...) {
        Logger::Instance().Warn("Failed to parse --set override: " + k + "=" + v);
    }
}

void App::ApplyCliOverrides(const harness::CliOptions& cli) {
    renderConfig_.debugView = ParseDebugView(cli.initialView);
    for (const auto& [k, v] : cli.overrides) {
        ApplyOverrideKeyValue(k, v);
    }
}

void App::ScrollCallback(GLFWwindow* window, double /*xoffset*/, double yoffset) {
    if (auto* app = static_cast<App*>(glfwGetWindowUserPointer(window))) {
        if (!app->inspector_.WantsMouse() || app->radialWheelOpen_) {
            app->pendingScroll_ += yoffset;
        }
    }
}

void App::KeyCallback(GLFWwindow* window, int key, int /*scancode*/, int action, int mods) {
    auto* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    if (!app || action != GLFW_PRESS) return;

    const bool ctrlHeld = (mods & GLFW_MOD_CONTROL) != 0;

    // Illustrated Story Cutscene Modal captures keyboard cleanly
    if (app->cutsceneUi_.IsCutsceneOpen()) {
        if (key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER) {
            app->cutsceneUi_.AdvanceOrFinish();
        } else if (key == GLFW_KEY_ESCAPE) {
            app->cutsceneUi_.CloseCutscene(true);
        }
        return;
    }

    // Live 3D In-Game Cinematic Camera Cutscene: Space / Enter / Esc skips immediately!
    if (app->inGameCine_.active) {
        if (key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER || key == GLFW_KEY_ESCAPE) {
            app->EndInGameCinematic(true);
        }
        return;
    }

    if (key == GLFW_KEY_TAB) {
        if (app->activeExp_ == ActiveExperience::Hub || app->inspector_.WantsKeyboard()) return;
        const bool modalActive = app->showHelpModal_ || app->showCampaignMap_
            || (app->activeExp_ == ActiveExperience::Primordia && app->director_.Mode() != game::GameMode::Playing)
            || (app->activeExp_ == ActiveExperience::Helioclast && (app->helioSim_.Mode() != helioclast::HelioMode::Playing || app->helioSim_.IsRelicDraftOpen()));
        if (!app->renderConfig_.inspectorOpen && modalActive) return;
        app->renderConfig_.inspectorOpen = !app->renderConfig_.inspectorOpen;
        if (app->renderConfig_.inspectorOpen) {
            app->ClearInteractiveDragState();
            if (app->scoutPovActive_) {
                app->ToggleScoutPov();
            }
            app->showHelpModal_ = false;
            app->showQuickSettings_ = false;
            app->radialWheelOpen_ = false;
            app->radialToggleSticky_ = false;
            app->armedPowerSlot_ = -1;
            app->helioPlacementKind_ = -1;
        }
        return;
    }
    if (app->inspector_.WantsKeyboard()) return;

    if (key == GLFW_KEY_F5) {
        app->requestReloadShaders_ = true;
        return;
    }
    if (app->activeExp_ == ActiveExperience::Primordia) {
        if (key == GLFW_KEY_F9)  { app->pendingDemoPreset_ = 9;  return; }
        if (key == GLFW_KEY_F10) { app->pendingDemoPreset_ = 10; return; }
        if (key == GLFW_KEY_F11) { app->pendingDemoPreset_ = 11; return; }
    }
    if (key == GLFW_KEY_F12 && app->activeExp_ != ActiveExperience::Hub) {
        app->requestResetHero_ = true;
        return;
    }

    if (key == GLFW_KEY_ESCAPE) {
        if (app->renderConfig_.inspectorOpen) {
            if (!app->inspector_.WantsKeyboard()) {
                app->renderConfig_.inspectorOpen = false;
            }
            return;
        }
        if (app->activeExp_ == ActiveExperience::Hub) {
            if (app->arcadeHub_.ActiveTab() != 0) {
                app->arcadeHub_.SetActiveTab(0);
            }
            return;
        }
        if (app->activeExp_ == ActiveExperience::Helioclast) {
            if (app->helioHud_.CloseAudioPopover()) return;
            if (app->showHelpModal_) app->showHelpModal_ = false;
            else if (app->helioSim_.IsRelicDraftOpen()) return;
            else if (app->helioPlacementKind_ >= 0) app->helioPlacementKind_ = -1;
            else if (app->helioSim_.SelectedConstructId() >= 0) app->helioSim_.SetSelectedConstruct(-1);
            else {
                app->ClearInteractiveDragState();
                app->helioSim_.TogglePause();
            }
            return;
        }
        if (app->radialWheelOpen_) {
            app->radialWheelOpen_ = false;
            app->radialToggleSticky_ = false;
        } else if (app->showQuickSettings_) {
            app->showQuickSettings_ = false;
        } else if (app->armedPowerSlot_ >= 0) {
            app->armedPowerSlot_ = -1;
        } else if (app->showHelpModal_) {
            app->showHelpModal_ = false;
        } else if (app->showCampaignMap_) {
            app->showCampaignMap_ = false;
        } else if (app->director_.Mode() == game::GameMode::MainMenu) {
            app->FlushProfileStats(true);
            app->ResetTransientSessionState();
            app->hangPreviewWasPrim_ = false;
            app->renderConfig_.sunAzimuthDeg = 46.0f;
            app->renderConfig_.sunElevationDeg = 27.0f;
            app->helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
            app->activeExp_ = ActiveExperience::Hub;
            app->arcadeHub_.SetHighlightedExperience(1);
        } else {
            app->ClearInteractiveDragState();
            app->director_.TogglePause();
        }
        return;
    }

    if (app->activeExp_ == ActiveExperience::Hub) return;

    if (key == GLFW_KEY_H && !app->renderConfig_.inspectorOpen && !app->inspector_.WantsKeyboard()) {
        bool blockedByModal = app->showCampaignMap_;
        if (app->activeExp_ == ActiveExperience::Helioclast) {
            blockedByModal = blockedByModal
                          || app->helioSim_.IsRelicDraftOpen()
                          || app->helioSim_.Mode() != helioclast::HelioMode::Playing;
        } else if (app->activeExp_ == ActiveExperience::Primordia) {
            blockedByModal = blockedByModal
                          || app->director_.Mode() != game::GameMode::Playing;
        }
        if (!blockedByModal) {
            app->showHelpModal_ = !app->showHelpModal_;
            if (app->showHelpModal_) app->ClearInteractiveDragState();
        }
        return;
    }
    if (key == GLFW_KEY_B && !app->renderConfig_.inspectorOpen && !app->inspector_.WantsKeyboard()) {
        bool blockedByModal = app->showHelpModal_ || app->showCampaignMap_
            || (app->activeExp_ == ActiveExperience::Helioclast && (app->helioSim_.Mode() != helioclast::HelioMode::Playing || app->helioSim_.IsRelicDraftOpen()))
            || (app->activeExp_ == ActiveExperience::Primordia && app->director_.Mode() != game::GameMode::Playing);
        if (!blockedByModal) {
            app->showAiOverlay_ = !app->showAiOverlay_;
        }
        return;
    }

    if (app->inspector_.WantsKeyboard() || app->showHelpModal_) return;

    // =========================================================================
    // HELIOCLAST KEYBOARD BINDINGS (strictly isolated — never falls through)
    // =========================================================================
    if (app->activeExp_ == ActiveExperience::Helioclast) {
        if (!app->renderConfig_.inspectorOpen
            && app->helioSim_.Mode() == helioclast::HelioMode::Playing
            && !app->helioSim_.IsRelicDraftOpen()) {
            if (key == GLFW_KEY_F2 || key == GLFW_KEY_C) { app->ToggleScoutPov(); return; }
            if (key == GLFW_KEY_SPACE) { app->helioPendingFlare_ = true; return; }
            if (key == GLFW_KEY_F)     { app->helioPendingNova_ = true; return; }
            if (key == GLFW_KEY_G)     { app->helioPendingOrbital_ = true; return; }
            if (key == GLFW_KEY_ENTER) { app->helioPendingStartWave_ = true; return; }
            if (key == GLFW_KEY_DELETE || key == GLFW_KEY_BACKSPACE) { app->helioPendingDelete_ = true; return; }
            if (key == GLFW_KEY_P) { app->timeStep_.TogglePaused(); return; }
            if (key == GLFW_KEY_COMMA) {
                app->timeStep_.SetPaused(false);
                app->timeStep_.SetTimeScale(app->timeStep_.TimeScale() > 1.2f ? 1.0f : 0.5f);
                return;
            }
            if (key == GLFW_KEY_PERIOD) {
                app->timeStep_.SetPaused(false);
                app->timeStep_.SetTimeScale(app->timeStep_.TimeScale() < 0.8f ? 1.0f : 2.0f);
                return;
            }
            if (!ctrlHeld) {
                if (key == GLFW_KEY_1) { app->helioPendingQuickKey_ = 0; return; }
                if (key == GLFW_KEY_2) { app->helioPendingQuickKey_ = 1; return; }
                if (key == GLFW_KEY_3) { app->helioPendingQuickKey_ = 2; return; }
                if (key == GLFW_KEY_4) { app->helioPendingQuickKey_ = 3; return; }
                if (key == GLFW_KEY_5) { app->helioPendingQuickKey_ = 4; return; }
                if (key == GLFW_KEY_6) { app->helioPendingQuickKey_ = 5; return; }
            }
        }
        return;
    }

    // =========================================================================
    // PRIMORDIA KEYBOARD BINDINGS
    // =========================================================================
    const bool primPlaying = (app->director_.Mode() == game::GameMode::Playing);

    if (key == GLFW_KEY_M && !app->renderConfig_.inspectorOpen && primPlaying) {
        app->ToggleTacticalMapView();
        return;
    }
    if (key == GLFW_KEY_F1 && !app->renderConfig_.inspectorOpen && primPlaying) {
        app->zenPhotoMode_ = !app->zenPhotoMode_;
        return;
    }
    if (key == GLFW_KEY_F2 && !app->renderConfig_.inspectorOpen && primPlaying) {
        app->ToggleScoutPov();
        return;
    }

    if (primPlaying || app->renderConfig_.inspectorOpen) {
        if (key == GLFW_KEY_SPACE) {
            app->timeStep_.TogglePaused();
            return;
        }
        if (key == GLFW_KEY_COMMA) {
            app->timeStep_.SetPaused(false);
            app->timeStep_.SetTimeScale(app->timeStep_.TimeScale() > 1.2f ? 1.0f : 0.5f);
            return;
        }
        if (key == GLFW_KEY_PERIOD) {
            app->timeStep_.SetPaused(false);
            app->timeStep_.SetTimeScale(app->timeStep_.TimeScale() < 0.8f ? 1.0f : 2.0f);
            return;
        }
    }

    // Graphics & Simulation Debug Views: [Ctrl + 1..0 / -] or while Inspector is open
    if (ctrlHeld || app->renderConfig_.inspectorOpen) {
        if (key == GLFW_KEY_1) { app->renderConfig_.debugView = DebugViewMode::FinalLit; return; }
        if (key == GLFW_KEY_2) { app->renderConfig_.debugView = DebugViewMode::GAlbedo; return; }
        if (key == GLFW_KEY_3) { app->renderConfig_.debugView = DebugViewMode::GNormal; return; }
        if (key == GLFW_KEY_4) { app->renderConfig_.debugView = DebugViewMode::GDepthLinear; return; }
        if (key == GLFW_KEY_5) { app->renderConfig_.debugView = DebugViewMode::GEntityId; return; }
        if (key == GLFW_KEY_6) { app->renderConfig_.debugView = DebugViewMode::CsmCascades; return; }
        if (key == GLFW_KEY_7) { app->renderConfig_.debugView = DebugViewMode::QuadView; return; }
        if (key == GLFW_KEY_8) { app->renderConfig_.debugView = DebugViewMode::SimWaterDepth; return; }
        if (key == GLFW_KEY_9) { app->renderConfig_.debugView = DebugViewMode::SimWaterVelocity; return; }
        if (key == GLFW_KEY_0) { app->renderConfig_.debugView = DebugViewMode::SimWaterFlux; return; }
        if (key == GLFW_KEY_MINUS) { app->renderConfig_.debugView = DebugViewMode::SimTerrainHeight; return; }
        return;
    }

    if (!primPlaying) return;

    // Standard PC God-Game Hotkeys in Play Mode:
    // Targeted powers [1,2,3,5]: 1st press arms targeting cursor, 2nd press of same key casts immediately!
    // [4] Cryo-Lock is global -> triggers immediately!
    auto handlePowerKey = [&](int slot) {
        if (slot == 3) {
            app->pendingPowerSlot_ = 3;
            app->armedPowerSlot_ = -1;
        } else if (app->armedPowerSlot_ == slot) {
            app->pendingPowerSlot_ = slot;
            app->armedPowerSlot_ = -1;
        } else if (app->director_.PowerCharges(slot) > 0) {
            app->armedPowerSlot_ = slot;
        }
    };
    if (key == GLFW_KEY_1) { handlePowerKey(0); return; }
    if (key == GLFW_KEY_2) { handlePowerKey(1); return; }
    if (key == GLFW_KEY_3) { handlePowerKey(2); return; }
    if (key == GLFW_KEY_4) { handlePowerKey(3); return; }
    if (key == GLFW_KEY_5) { handlePowerKey(4); return; }
    if (key == GLFW_KEY_6) { app->pendingBlessing_ = 1; return; }

    if (app->director_.IsSandbox()) {
        if (key == GLFW_KEY_T) { app->requestTsunamiKey_ = true; return; }
        if (key == GLFW_KEY_L) { app->renderConfig_.eruptionRate = (app->renderConfig_.eruptionRate > 0.1f) ? 0.0f : 6.0f; return; }
    }
    if (key == GLFW_KEY_LEFT_BRACKET) app->breath_.AdjustRadius(-2.0f);
    else if (key == GLFW_KEY_RIGHT_BRACKET) app->breath_.AdjustRadius(2.0f);
    else if (key == GLFW_KEY_Z) app->breath_.SetPickupFilter(game::BreathMaterial::None);
    else if (key == GLFW_KEY_X) app->breath_.SetPickupFilter(game::BreathMaterial::Sand);
    else if (key == GLFW_KEY_G) app->breath_.SetPickupFilter(game::BreathMaterial::Soil);
    else if (key == GLFW_KEY_C) app->breath_.SetPickupFilter(game::BreathMaterial::Water);
    else if (key == GLFW_KEY_V) app->breath_.SetPickupFilter(game::BreathMaterial::Lava);
}

void App::ProcessInteractiveInput(double dt, bool allowViewportControl) {
    GLFWwindow* win = glContext_.Window();
    if (!win) return;

    // Allow WASD/Arrow/QERF keyboard navigation even when hovering over a HUD bar (only block if a modal or text box is active)
    const bool allowKeyboardNav = !inspector_.WantsKeyboard() && !showHelpModal_ && !showCampaignMap_
        && !cutsceneUi_.IsCutsceneOpen() && !inGameCine_.active
        && (director_.Mode() == game::GameMode::Playing || director_.Mode() == game::GameMode::MainMenu);

    if (allowKeyboardNav) {
        float panRight = 0.0f;
        float panFwd = 0.0f;
        if (glfwGetKey(win, GLFW_KEY_D) == GLFW_PRESS) panRight += 1.0f;
        if (glfwGetKey(win, GLFW_KEY_A) == GLFW_PRESS) panRight -= 1.0f;
        if (glfwGetKey(win, GLFW_KEY_W) == GLFW_PRESS) panFwd += 1.0f;
        if (glfwGetKey(win, GLFW_KEY_S) == GLFW_PRESS) panFwd -= 1.0f;

        glm::vec2 panDir(panRight, panFwd);
        float len = glm::length(panDir);
        if (len > 1e-4f) {
            panDir /= len;
            float scale = static_cast<float>(dt) * (scoutPovActive_ ? 1.45f : 0.85f);
            camera_.Pan(panDir.x * scale, panDir.y * scale, static_cast<float>(dt));
            if (scoutPovActive_) {
                float gh = renderer_.Heightfield().SampleHeight(camera_.Target().x, camera_.Target().z);
                camera_.SetTargetY(std::max(gh, renderer_.Fluid().SeaLevel()) + 4.2f);
            }
            director_.Tutorial().movedCamera = true;
        }
    }

    const bool primModalOpen = showHelpModal_ || showCampaignMap_ || cutsceneUi_.IsCutsceneOpen()
        || inGameCine_.active || director_.Mode() != game::GameMode::Playing;

    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);

    // Handle Hold-Shift 8-Wedge Radial God-Wheel BEFORE the ImGui mouse-capture early return!
    // Otherwise ##RadialWheelCapture sets WantsMouse() -> allowViewportControl=false on the very next frame,
    // which would close & reopen the wheel at 60 Hz while Shift is held.
    bool shiftHeld = (glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
    if (!renderConfig_.inspectorOpen && !inspector_.WantsKeyboard() && !primModalOpen) {
        if (shiftHeld && !leftShiftWasDown_) {
            radialWheelOpen_ = true;
            radialToggleSticky_ = false;
            radialUsedScroll_ = false;
            radialCenter_ = glm::vec2(static_cast<float>(mx), static_cast<float>(my));
        } else if (!shiftHeld && leftShiftWasDown_) {
            if (radialWheelOpen_ && !radialToggleSticky_ && !radialUsedScroll_) {
                int w = lastHoveredRadialWedge_;
                if (w >= 0 && w < 5) {
                    if (director_.PowerCharges(w) > 0) {
                        if (w == 3) pendingPowerSlot_ = 3;
                        else armedPowerSlot_ = w;
                    }
                } else if (w == 5) {
                    breath_.SetPickupFilter(game::BreathMaterial::Sand);
                } else if (w == 6) {
                    breath_.SetPickupFilter(game::BreathMaterial::Water);
                } else if (w == 7) {
                    pendingBlessing_ = 1;
                } else if (w == 8) {
                    breath_.SetPickupFilter(game::BreathMaterial::None);
                }
            }
            if (!radialToggleSticky_) {
                radialWheelOpen_ = false;
            }
        }
        // Allow Shift + Scroll to adjust brush radius cleanly even while the radial capture window is open
        if (shiftHeld && std::abs(pendingScroll_) > 1e-4) {
            breath_.AdjustRadius(static_cast<float>(pendingScroll_) * 1.5f);
            radialUsedScroll_ = true;
            radialWheelOpen_ = false;
            pendingScroll_ = 0.0;
        }
        leftShiftWasDown_ = shiftHeld;
    } else {
        if (primModalOpen || renderConfig_.inspectorOpen) {
            radialWheelOpen_ = false;
            radialToggleSticky_ = false;
        }
        leftShiftWasDown_ = shiftHeld;
    }

    if (!renderConfig_.inspectorOpen && (radialWheelOpen_ || showQuickSettings_)) {
        wantInhale_ = false;
        wantExhale_ = false;
        orbiting_ = false;
        return;
    }

    if (primModalOpen || (!allowViewportControl && !orbiting_)) {
        if (primModalOpen) orbiting_ = false;
        pendingScroll_ = 0.0;
        rmbWasDown_ = false;
        rmbStartedEmpty_ = false;
        wantInhale_ = false;
        wantExhale_ = false;
        return;
    }

    bool altHeld = (glfwGetKey(win, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);

    if (allowViewportControl && std::abs(pendingScroll_) > 1e-4) {
        camera_.Zoom(static_cast<float>(pendingScroll_));
        pendingScroll_ = 0.0;
    }

    if (allowKeyboardNav) {
        // Standard PC God-Game Camera Rotate & Tilt:
        //   Arrow keys always work; Q / E / R / F disabled while Inspector uses Q/E/R for ImGuizmo!
        float yawKey = 0.0f, pitchKey = 0.0f;
        const bool allowLetterOrbit = !renderConfig_.inspectorOpen;
        if ((allowLetterOrbit && glfwGetKey(win, GLFW_KEY_Q) == GLFW_PRESS) || glfwGetKey(win, GLFW_KEY_LEFT) == GLFW_PRESS)  yawKey += 85.0f;
        if ((allowLetterOrbit && glfwGetKey(win, GLFW_KEY_E) == GLFW_PRESS) || glfwGetKey(win, GLFW_KEY_RIGHT) == GLFW_PRESS) yawKey -= 85.0f;
        if ((allowLetterOrbit && glfwGetKey(win, GLFW_KEY_R) == GLFW_PRESS) || glfwGetKey(win, GLFW_KEY_UP) == GLFW_PRESS)    pitchKey += 55.0f;
        if ((allowLetterOrbit && glfwGetKey(win, GLFW_KEY_F) == GLFW_PRESS) || glfwGetKey(win, GLFW_KEY_DOWN) == GLFW_PRESS)  pitchKey -= 55.0f;
        if (std::abs(yawKey) > 1e-3f || std::abs(pitchKey) > 1e-3f) {
            camera_.Orbit(yawKey * static_cast<float>(dt), pitchKey * static_cast<float>(dt));
            director_.Tutorial().movedCamera = true;
        }
    }

    bool lmb = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    bool rmb = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    bool mmb = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;

    if (suppressMouseUntilRelease_) {
        if (!lmb && !rmb) {
            suppressMouseUntilRelease_ = false;
        } else {
            wantInhale_ = false;
            wantExhale_ = false;
            orbiting_ = false;
            rmbWasDown_ = rmb;
            return;
        }
    }

    // Smart RMB state: when Breath Orb is EMPTY on RMB press, RMB Drag orbits freely!
    // When carrying material (fill > 0.01), RMB holds to Exhale/Paint!
    if (rmb && !rmbWasDown_) {
        rmbStartedEmpty_ = (breath_.State().fill <= 0.01f);
    }
    rmbWasDown_ = rmb;
    if (!rmb) {
        rmbStartedEmpty_ = false;
    }

    // Update 3D Breath terrain/ocean ray-hit cursor when in Play mode
    if (!renderConfig_.inspectorOpen) {
        int winW = 1, winH = 1;
        glfwGetWindowSize(win, &winW, &winH);
        breath_.UpdateCursorFromMouse(
            camera_, renderer_.Heightfield(),
            static_cast<float>(mx), static_cast<float>(my),
            static_cast<float>(winW), static_cast<float>(winH));
    }

    // Play Mode:
    //   If a Totem Power is armed: LMB casts it at 3D cursor; RMB cancels!
    //   Otherwise: LMB = Inhale, RMB = Exhale when carrying OR Free Orbit Drag when Breath Orb is empty!
    //   MMB Drag or Alt + Drag = Always Orbit (even while carrying material!)
    // Inspector Mode: RMB or MMB = Orbit (LMB = pick / ImGuizmo)!
    if (!renderConfig_.inspectorOpen && armedPowerSlot_ >= 0) {
        if (lmb && !altHeld && !mmb) {
            pendingPowerSlot_ = armedPowerSlot_;
            armedPowerSlot_ = -1;
            suppressMouseUntilRelease_ = true;
        } else if (rmb && !altHeld && !mmb) {
            armedPowerSlot_ = -1;
            suppressMouseUntilRelease_ = true;
        }
        wantInhale_ = false;
        wantExhale_ = false;
        orbiting_ = false;
        return;
    }

    bool doOrbit = renderConfig_.inspectorOpen
        ? (rmb || mmb)
        : (mmb || (altHeld && (lmb || rmb)) || (rmb && rmbStartedEmpty_));
    wantInhale_ = !renderConfig_.inspectorOpen && lmb && !altHeld && !mmb;
    wantExhale_ = !renderConfig_.inspectorOpen && rmb && !altHeld && !mmb && !rmbStartedEmpty_;

    if (doOrbit) {
        if (!orbiting_) {
            orbiting_ = true;
            lastMouseX_ = mx;
            lastMouseY_ = my;
        } else {
            double dx = mx - lastMouseX_;
            double dy = my - lastMouseY_;
            lastMouseX_ = mx;
            lastMouseY_ = my;
            if (std::abs(dx) + std::abs(dy) > 0.5) {
                camera_.Orbit(static_cast<float>(-dx * 0.25), static_cast<float>(dy * 0.22));
                director_.Tutorial().movedCamera = true;
            }
        }
    } else {
        orbiting_ = false;
    }
}

bool App::ComputeHelioMouseRay(double mx, double my, glm::vec3& outRo, glm::vec3& outRd) const {
    GLFWwindow* win = glContext_.Window();
    if (!win) return false;
    int winW = 1, winH = 1;
    glfwGetWindowSize(win, &winW, &winH);
    float ndcX = (2.0f * static_cast<float>(mx) / std::max(winW, 1)) - 1.0f;
    float ndcY = 1.0f - (2.0f * static_cast<float>(my) / std::max(winH, 1));

    // Camera::GetStandardProj() uses glm::perspectiveRH_NO ([-1, 1] NDC depth)!
    glm::mat4 invVP = glm::inverse(helioCamera_.GetStandardProj() * helioCamera_.GetView());
    glm::vec4 p0 = invVP * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    glm::vec4 p1 = invVP * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
    if (std::abs(p0.w) < 1e-5f || std::abs(p1.w) < 1e-5f) return false;

    outRo = glm::vec3(p0) / p0.w;
    glm::vec3 farPt = glm::vec3(p1) / p1.w;
    glm::vec3 d = farPt - outRo;
    float len = glm::length(d);
    if (len < 1e-5f) return false;
    outRd = d / len;
    return true;
}

bool App::RaycastHelioDeck(double mx, double my, glm::vec2& outXZ) const {
    glm::vec3 ro(0.0f), rd(0.0f);
    if (!ComputeHelioMouseRay(mx, my, ro, rd)) return false;
    if (ro.y <= 0.05f || rd.y >= -0.015f) return false;
    float t = (0.0f - ro.y) / rd.y;
    if (t <= 0.0f || t > 1400.0f) return false;
    glm::vec2 hitXZ(ro.x + rd.x * t, ro.z + rd.z * t);
    if (glm::length(hitXZ) > helioclast::HelioclastSim::kArenaRadius + 18.0f) return false;
    outXZ = hitXZ;
    return true;
}

bool App::RaycastHelioPlaneY(double mx, double my, float planeY, glm::vec2& outXZ) const {
    glm::vec3 ro(0.0f), rd(0.0f);
    if (!ComputeHelioMouseRay(mx, my, ro, rd)) return false;
    if (std::abs(rd.y) < 0.015f) return false;
    float t = (planeY - ro.y) / rd.y;
    if (t <= 0.0f || t > 1800.0f) return false;
    glm::vec2 hitXZ(ro.x + rd.x * t, ro.z + rd.z * t);
    float len = glm::length(hitXZ);
    if (len > 360.0f) hitXZ = (hitXZ / len) * 360.0f;
    outXZ = hitXZ;
    return true;
}

void App::ProcessHelioclastInput(double dt, bool allowViewportControl) {
    GLFWwindow* win = glContext_.Window();
    if (!win) return;

    const bool canAct = (!renderConfig_.inspectorOpen
        && helioSim_.Mode() == helioclast::HelioMode::Playing
        && !helioSim_.IsRelicDraftOpen()
        && !showHelpModal_
        && !inGameCine_.active);

    if (helioPendingFlare_) {
        helioPendingFlare_ = false;
        if (canAct) {
            if (timeStep_.IsPaused()) timeStep_.SetPaused(false);
            if (helioSim_.TriggerSolarFlare()) audio_.TriggerChime(true);
        }
    }
    if (helioPendingNova_) {
        helioPendingNova_ = false;
        if (canAct) {
            if (timeStep_.IsPaused()) timeStep_.SetPaused(false);
            if (helioSim_.TriggerChromaticNova()) {
                audio_.TriggerImpactBoom();
                helioCamera_.AddTrauma(0.55f);
                SpawnHelioAbilityBurst(helioRenderer_, glm::vec2(0.0f), glm::vec3(0.95f, 0.72f, 1.0f), 18.0f);
            }
        }
    }
    if (helioPendingOrbital_ || helioPendingOrbitalFromHud_) {
        const bool fromHud = helioPendingOrbitalFromHud_;
        helioPendingOrbital_ = false;
        helioPendingOrbitalFromHud_ = false;
        if (canAct) {
            if (timeStep_.IsPaused()) timeStep_.SetPaused(false);
            glm::vec2 target(0.0f);
            bool hasTarget = false;
            if (!fromHud && helioHoverValid_) {
                target = helioHoverXZ_;
                hasTarget = true;
            } else if (!helioSim_.Enemies().empty()) {
                if (const auto* boss = helioSim_.ActiveBoss()) {
                    target = boss->posXZ;
                } else {
                    float bestDist = 1e9f;
                    for (const auto& e : helioSim_.Enemies()) {
                        float d = glm::length(e.posXZ);
                        if (d < bestDist) {
                            bestDist = d;
                            target = e.posXZ;
                        }
                    }
                }
                hasTarget = true;
            }
            if (hasTarget && helioSim_.TriggerOrbitalStrike(target)) {
                audio_.TriggerImpactBoom();
                helioCamera_.AddTrauma(0.65f);
                SpawnHelioAbilityBurst(helioRenderer_, target, glm::vec3(1.0f, 0.56f, 0.16f), 13.0f);
            } else if (!hasTarget) {
                story_.PushComm(story::Speaker::LUX7, "LUX-7 // NO HOSTILE LOCK",
                    "Orbital Solar Strike standing by - wait for incoming enemies or hover your target point!", 3.2f, false);
            }
        }
    }
    if (helioPendingStartWave_) {
        helioPendingStartWave_ = false;
        if (canAct) {
            if (timeStep_.IsPaused()) timeStep_.SetPaused(false);
            if (helioSim_.StartNextWave()) audio_.TriggerLaserSnap();
        }
    }
    if (helioPendingDelete_) {
        helioPendingDelete_ = false;
        if (canAct && helioSim_.SelectedConstructId() >= 0) {
            helioSim_.SellConstruct(helioSim_.SelectedConstructId());
            audio_.TriggerLaserSnap();
        }
    }
    if (helioPendingQuickKey_ >= 0) {
        int k = helioPendingQuickKey_;
        helioPendingQuickKey_ = -1;
        if (canAct) {
            helioPlacementKind_ = (helioPlacementKind_ == k) ? -1 : k;
        }
    }

    auto selectedCanAim = [&]() -> bool {
        if (const auto* sel = helioSim_.FindConstruct(helioSim_.SelectedConstructId())) {
            return sel->kind != helioclast::ConstructKind::PhotoCollector
                && sel->kind != helioclast::ConstructKind::ApexSingularity;
        }
        return false;
    };

    // Always allow WASD camera pan and Q/E rotation even when hovering a HUD bar (unless modal/text box active)
    const bool allowHelioKeys = !inspector_.WantsKeyboard() && !showHelpModal_ && !cutsceneUi_.IsCutsceneOpen()
        && !inGameCine_.active && !helioSim_.IsRelicDraftOpen() && helioSim_.Mode() == helioclast::HelioMode::Playing;
    if (allowHelioKeys) {
        float panRight = 0.0f, panFwd = 0.0f;
        if (glfwGetKey(win, GLFW_KEY_A) == GLFW_PRESS) panRight -= 1.0f;
        if (glfwGetKey(win, GLFW_KEY_D) == GLFW_PRESS) panRight += 1.0f;
        if (glfwGetKey(win, GLFW_KEY_W) == GLFW_PRESS) panFwd   += 1.0f;
        if (glfwGetKey(win, GLFW_KEY_S) == GLFW_PRESS) panFwd   -= 1.0f;
        glm::vec2 panDir(panRight, panFwd);
        float pLen = glm::length(panDir);
        if (pLen > 1e-4f) {
            panDir /= pLen;
            helioCamera_.Pan(panDir.x * static_cast<float>(dt) * 0.65f, panDir.y * static_cast<float>(dt) * 0.65f, static_cast<float>(dt));
        }

        float rotDir = 0.0f;
        if (glfwGetKey(win, GLFW_KEY_Q) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_LEFT) == GLFW_PRESS)  rotDir -= 1.0f;
        if (glfwGetKey(win, GLFW_KEY_E) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_RIGHT) == GLFW_PRESS) rotDir += 1.0f;
        if (std::abs(rotDir) > 0.0f) {
            if (!renderConfig_.inspectorOpen && helioPlacementKind_ >= 0) {
                helioPlacementYaw_ += rotDir * static_cast<float>(dt) * 2.1f;
            } else if (!renderConfig_.inspectorOpen && selectedCanAim()) {
                helioSim_.RotateConstruct(helioSim_.SelectedConstructId(), rotDir * static_cast<float>(dt) * 1.9f);
            } else if (!renderConfig_.inspectorOpen) {
                helioCamera_.Orbit(-rotDir * static_cast<float>(dt) * 85.0f, 0.0f);
            }
        }
    }

    const bool helioModalOpen = showHelpModal_ || cutsceneUi_.IsCutsceneOpen() || inGameCine_.active
        || helioSim_.IsRelicDraftOpen() || helioSim_.Mode() != helioclast::HelioMode::Playing;
    const bool activeHelioDrag = orbiting_ || helioDraggingAim_ || helioDraggingConstructId_ >= 0;
    if (helioModalOpen || (!allowViewportControl && !activeHelioDrag)) {
        if (helioModalOpen) ClearInteractiveDragState();
        pendingScroll_ = 0.0;
        helioLmbWasDown_ = (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
        helioRmbCancelActive_ = false;
        helioHoverValid_ = false;
        return;
    }

    const bool shiftHeld = (glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
    if (allowViewportControl && std::abs(pendingScroll_) > 1e-4) {
        if (!renderConfig_.inspectorOpen && helioPlacementKind_ >= 0 && shiftHeld) {
            helioPlacementYaw_ += static_cast<float>(pendingScroll_) * 0.25f;
        } else if (!renderConfig_.inspectorOpen && shiftHeld && selectedCanAim()) {
            helioSim_.RotateConstruct(helioSim_.SelectedConstructId(), static_cast<float>(pendingScroll_) * 0.22f);
        } else {
            helioCamera_.Zoom(static_cast<float>(pendingScroll_));
        }
        pendingScroll_ = 0.0;
    }

    bool lmb = (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
    bool rmb = (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
    bool mmb = (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS);
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);

    // When Inspector is open, allow ONLY camera pan/orbit/zoom so ImGuizmo handles aren't hijacked!
    if (renderConfig_.inspectorOpen) {
        helioHoverValid_ = false;
        helioDraggingConstructId_ = -1;
        helioDraggingAim_ = false;
        helioDragExceededDeadzone_ = false;
        helioLmbWasDown_ = lmb;
        if (rmb || mmb) {
            if (!orbiting_) {
                orbiting_ = true;
                lastMouseX_ = mx;
                lastMouseY_ = my;
            } else {
                double dx = mx - lastMouseX_;
                double dy = my - lastMouseY_;
                lastMouseX_ = mx;
                lastMouseY_ = my;
                if (std::abs(dx) + std::abs(dy) > 0.5) {
                    helioCamera_.Orbit(static_cast<float>(-dx * 0.25), static_cast<float>(dy * 0.22));
                }
            }
        } else {
            orbiting_ = false;
        }
        return;
    }

    helioHoverValid_ = RaycastHelioDeck(mx, my, helioHoverXZ_);
    glm::vec3 mouseRo(0.0f), mouseRd(0.0f);
    bool hasRay = ComputeHelioMouseRay(mx, my, mouseRo, mouseRd);

    // Consume RMB cancel without simultaneously orbiting on the same click!
    if (rmb && helioPlacementKind_ >= 0) {
        helioPlacementKind_ = -1;
        helioRmbCancelActive_ = true;
    }
    if (!rmb) {
        helioRmbCancelActive_ = false;
    }

    if (((rmb && !helioRmbCancelActive_) || mmb) && helioDraggingConstructId_ < 0 && !helioDraggingAim_) {
        if (!orbiting_) {
            orbiting_ = true;
            lastMouseX_ = mx;
            lastMouseY_ = my;
        } else {
            double dx = mx - lastMouseX_;
            double dy = my - lastMouseY_;
            lastMouseX_ = mx;
            lastMouseY_ = my;
            if (std::abs(dx) + std::abs(dy) > 0.5) {
                helioCamera_.Orbit(static_cast<float>(-dx * 0.25), static_cast<float>(dy * 0.22));
            }
        }
    } else {
        orbiting_ = false;
    }

    // Left-Click & Drag: Place ghost, drag Golden Aim Handle (3D ray-sphere + deck fallback), or drag Construct!
    if (lmb && !helioLmbWasDown_) {
        if (helioPlacementKind_ >= 0) {
            if (helioHoverValid_) {
                int placed = helioSim_.PlaceConstruct(
                    static_cast<helioclast::ConstructKind>(helioPlacementKind_), helioHoverXZ_, helioPlacementYaw_);
                if (placed >= 0) {
                    audio_.TriggerLaserSnap();
                    if (!shiftHeld) helioPlacementKind_ = -1;
                }
            }
        } else {
            // Find closest construct hit so tight aim-orb radius doesn't steal clicks on a closer adjacent construct!
            int picked = -1;
            float bestConstructT = 1e9f;
            if (hasRay) {
                for (const auto& c : helioSim_.Constructs()) {
                    float t = 0.0f;
                    if (RaySphereHit(mouseRo, mouseRd, glm::vec3(c.posXZ.x, 1.8f, c.posXZ.y), 3.1f, t) && t < bestConstructT) {
                        bestConstructT = t;
                        picked = c.id;
                    }
                }
            }

            bool startedAim = false;
            if (const auto* sel = helioSim_.FindConstruct(helioSim_.SelectedConstructId())) {
                glm::vec2 aimPt(0.0f);
                if (helioSim_.ComputeAimHandlePosXZ(*sel, aimPt)) {
                    float aimHitT = 1e9f;
                    bool sphereHit = hasRay && RaySphereHit(mouseRo, mouseRd, glm::vec3(aimPt.x, 2.2f, aimPt.y), 2.1f, aimHitT);
                    glm::vec2 aimPlaneHit(0.0f);
                    bool planeHit = RaycastHelioPlaneY(mx, my, 2.2f, aimPlaneHit) && glm::length(aimPlaneHit - aimPt) <= 2.9f;
                    bool blockedByCloserOther = (picked >= 0 && picked != sel->id && bestConstructT + 0.5f < aimHitT);
                    if ((sphereHit || planeHit) && !blockedByCloserOther) {
                        helioDraggingAim_ = true;
                        startedAim = true;
                    }
                }
            }
            if (!startedAim) {
                if (picked < 0 && helioHoverValid_) {
                    picked = helioSim_.PickConstructAt(helioHoverXZ_, 4.4f);
                }
                helioSim_.SetSelectedConstruct(picked);
                if (picked >= 0) {
                    helioDraggingConstructId_ = picked;
                    helioDragStartX_ = mx;
                    helioDragStartY_ = my;
                    helioDragExceededDeadzone_ = false;
                }
            }
        }
    } else if (lmb) {
        if (helioDraggingAim_ && helioSim_.SelectedConstructId() >= 0) {
            glm::vec2 aimWorldXZ(0.0f);
            if (RaycastHelioPlaneY(mx, my, 2.2f, aimWorldXZ)) {
                if (const auto* sel = helioSim_.FindConstruct(helioSim_.SelectedConstructId())) {
                    glm::vec2 d = aimWorldXZ - sel->posXZ;
                    if (glm::length(d) > 0.35f) {
                        float targetYaw = std::atan2(d.y, d.x);
                        if (sel->kind == helioclast::ConstructKind::HeliostatMirror) {
                            // Direct-aim reflected laser toward cursor using angle bisector n = normalize(R - I)!
                            float bestPow = -1.0f;
                            glm::vec2 inDir(0.0f);
                            for (const auto& b : helioSim_.Beams()) {
                                if (b.hitConstructId == sel->id && b.sourceConstructId != sel->id) {
                                    glm::vec2 bd = b.endXZ - b.startXZ;
                                    float blen = glm::length(bd);
                                    if (blen > 0.1f && b.power > bestPow) {
                                        bestPow = b.power;
                                        inDir = bd / blen;
                                    }
                                }
                            }
                            if (bestPow > 0.0f) {
                                glm::vec2 desiredOut = glm::normalize(d);
                                glm::vec2 bisector = desiredOut - inDir;
                                if (glm::length(bisector) <= 0.08f) {
                                    bisector = glm::vec2(-inDir.y, inDir.x);
                                }
                                targetYaw = std::atan2(bisector.y, bisector.x);
                            }
                        }
                        helioSim_.SetConstructYaw(sel->id, targetYaw);
                    }
                }
            }
        } else if (helioDraggingConstructId_ >= 0 && helioHoverValid_) {
            double distPx = std::hypot(mx - helioDragStartX_, my - helioDragStartY_);
            if (distPx >= 6.0) {
                helioDragExceededDeadzone_ = true;
            }
            if (helioDragExceededDeadzone_) {
                helioSim_.MoveConstruct(helioDraggingConstructId_, helioHoverXZ_);
            }
        }
    } else if (!lmb) {
        helioDraggingConstructId_ = -1;
        helioDraggingAim_ = false;
        helioDragExceededDeadzone_ = false;
    }
    helioLmbWasDown_ = lmb;
}

void App::ExecuteScriptCommands(
    const std::vector<harness::ScriptCommand>& cmds,
    const harness::CliOptions& cli,
    std::vector<std::string>& outShots) {
    for (const auto& cmd : cmds) {
        switch (cmd.type) {
            case harness::ScriptCmdType::SetTargetCam:
                camera_.SetLookTarget(glm::vec3(cmd.f[0], cmd.f[1], cmd.f[2]), cmd.f[3], cmd.f[4], cmd.f[5]);
                break;
            case harness::ScriptCmdType::SetSun:
                renderConfig_.sunAzimuthDeg = cmd.f[0];
                renderConfig_.sunElevationDeg = cmd.f[1];
                break;
            case harness::ScriptCmdType::SetView:
                renderConfig_.debugView = ParseDebugView(cmd.textA);
                break;
            case harness::ScriptCmdType::SetInspector:
                renderConfig_.inspectorOpen = cmd.flag;
                break;
            case harness::ScriptCmdType::SetParam: {
                ApplyOverrideKeyValue(cmd.textA, cmd.textB);
                break;
            }
            case harness::ScriptCmdType::WaterMode:
                renderConfig_.closedBasinMode = cmd.flag;
                break;
            case harness::ScriptCmdType::ResetWater:
                renderer_.Fluid().ResetWater(cmd.flag);
                break;
            case harness::ScriptCmdType::SpringToggle:
                renderConfig_.springEnabled = cmd.flag;
                break;
            case harness::ScriptCmdType::SpawnWater:
                renderer_.Fluid().QueueWaterDrop(cmd.f[0], cmd.f[1], cmd.f[2], cmd.f[3]);
                break;
            case harness::ScriptCmdType::SpawnLava:
                renderer_.Fluid().QueueLavaDrop(cmd.f[0], cmd.f[1], cmd.f[2], cmd.f[3]);
                break;
            case harness::ScriptCmdType::EruptRate:
                renderConfig_.eruptionRate = cmd.f[0];
                break;
            case harness::ScriptCmdType::Inhale: {
                game::BreathMaterial filter = game::BreathMaterial::None;
                if (cmd.textA == "sand") filter = game::BreathMaterial::Sand;
                else if (cmd.textA == "water") filter = game::BreathMaterial::Water;
                else if (cmd.textA == "lava") filter = game::BreathMaterial::Lava;
                breath_.StartScriptedAction(1, cmd.f[0], cmd.f[1], static_cast<int>(cmd.waitTicks), filter, renderer_.Heightfield());
                break;
            }
            case harness::ScriptCmdType::Exhale:
                breath_.StartScriptedAction(2, cmd.f[0], cmd.f[1], static_cast<int>(cmd.waitTicks), game::BreathMaterial::None, renderer_.Heightfield());
                break;
            case harness::ScriptCmdType::BrushRadius:
                breath_.SetRadius(cmd.f[0]);
                break;
            case harness::ScriptCmdType::Power: {
                int pId = 3;
                if (cmd.textA == "rain" || cmd.textA == "rainstorm") {
                    pId = 4;
                } else if (cmd.textA == "uplift") {
                    pId = 5;
                } else if (cmd.textA == "still" || cmd.textA == "stillwater") {
                    pId = 6;
                    renderConfig_.stillWaterTimer = 10.0f;
                } else if (cmd.textA == "wildfire" || cmd.textA == "fire") {
                    pId = 7;
                } else if (cmd.textA == "meteor" || cmd.textA == "blast") {
                    pId = 8;
                }
                renderer_.Fluid().QueueTotemPower(pId, cmd.f[0], cmd.f[1], cmd.f[2]);
                break;
            }
            case harness::ScriptCmdType::LoadLevel:
                LoadLevelAndRebuild(cmd.textA, false, 0);
                break;
            case harness::ScriptCmdType::SetHud:
                showGameHud_ = cmd.flag;
                break;
            case harness::ScriptCmdType::SetMenu:
                director_.SetMode(cmd.flag ? game::GameMode::MainMenu : game::GameMode::Playing);
                if (cmd.flag) showGameHud_ = true;
                break;
            case harness::ScriptCmdType::SetHelp:
                showHelpModal_ = cmd.flag;
                if (cmd.flag) showGameHud_ = true;
                break;
            case harness::ScriptCmdType::SetCampaignMap:
                showCampaignMap_ = cmd.flag;
                if (cmd.flag) {
                    director_.SetMode(game::GameMode::MainMenu);
                    showGameHud_ = true;
                }
                break;
            case harness::ScriptCmdType::SetSandbox:
                StartSandboxAndRebuild(sim::ParseArchetype(cmd.textA), currentSeed_);
                showCampaignMap_ = false;
                showGameHud_ = cmd.flag;
                if (!cmd.flag) director_.SetMode(game::GameMode::Playing);
                break;
            case harness::ScriptCmdType::SetArchetype: {
                auto arch = sim::ParseArchetype(cmd.textA);
                renderer_.RebuildIsland(currentSeed_, !renderConfig_.closedBasinMode, arch);
                director_.OnIslandRebuilt(renderer_.Heightfield(), renderConfig_);
                naturePodCooldowns_.assign(renderer_.Heightfield().stats.naturePods.size(), 0.0f);
                renderer_.UpdateAnimatedAgents(
                    director_.Villagers().PackedGpuAgents(),
                    director_.Villagers().DrawRanges(),
                    director_.Villagers().Totems());
                break;
            }
            case harness::ScriptCmdType::DemoPreset:
                ActivateDemoPreset(cmd.iVal);
                break;
            case harness::ScriptCmdType::Tsunami:
                renderer_.Fluid().TriggerTsunami(cmd.iVal, cmd.f[0], static_cast<int>(cmd.waitTicks));
                break;
            case harness::ScriptCmdType::StepSim:
                for (uint64_t k = 0; k < cmd.waitTicks; ++k) {
                    renderer_.StepFluidTick(renderConfig_, shaders_, nullptr);
                }
                break;
            case harness::ScriptCmdType::OrbitMotion:
                scriptOrbitYaw_   = cmd.f[0];
                scriptOrbitPitch_ = cmd.f[1];
                scriptOrbitDist_  = cmd.f[2];
                break;
            case harness::ScriptCmdType::LightningStrike:
                renderConfig_.lightningFlash = std::clamp(cmd.f[0], 0.0f, 1.5f);
                renderConfig_.lightningAzimuth = cmd.f[1];
                cliLightningOverride_ = false;
                break;
            case harness::ScriptCmdType::CaptureShot: {
                renderer_.RenderFrame(camera_, renderConfig_, timeStep_.SimTime(), shaders_, profiler_);
                std::filesystem::path outPath = std::filesystem::path(cli.outDir) / (cmd.textA + ".png");
                bool ok = false;
                if (renderConfig_.inspectorOpen || showGameHud_) {
                    int sw = glContext_.FramebufferWidth();
                    int sh = glContext_.FramebufferHeight();
                    glBindFramebuffer(GL_FRAMEBUFFER, 0);
                    glViewport(0, 0, sw, sh);
                    glClearColor(0.06f, 0.07f, 0.09f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    if (!renderConfig_.inspectorOpen) {
                        renderer_.BlitLdrToSwapchain(sw, sh);
                    }
                    inspector_.BeginFrame();
                    if (renderConfig_.inspectorOpen) {
                        inspector_.Draw(renderer_, camera_, renderConfig_, timeStep_, glContext_, profiler_, shaders_, currentSeed_);
                    } else {
                        game::HudViewState vs{
                            true, showHelpModal_, showCampaignMap_, showQuickSettings_,
                            zenPhotoMode_, tacticalMapView_, armedPowerSlot_, radialWheelOpen_, radialCenter_};
                        hud_.Draw(director_, breath_, renderer_, camera_, renderConfig_, timeStep_, profiler_, inspector_.Fonts(), vs);
                    }
                    inspector_.EndFrame();
                    ok = harness::CaptureBackbufferToPng(sw, sh, outPath);
                } else {
                    ok = harness::CaptureTextureRgba8ToPng(
                        renderer_.LdrTextureId(), renderer_.RenderWidth(), renderer_.RenderHeight(), outPath);
                }
                if (ok) {
                    outShots.push_back(outPath.string());
                }
                break;
            }
            case harness::ScriptCmdType::WaitTicks:
                break;
        }
    }
}

int App::Run(const harness::CliOptions& cli) {
    if (cli.showHelp) {
        std::cout << harness::UsageString();
        return 0;
    }

    AppConfig appCfg;
    appCfg.width = cli.width;
    appCfg.height = cli.height;
    appCfg.headless = cli.headless;
    appCfg.seed = cli.seed;
    currentSeed_ = cli.seed;
    isHeadless_ = cli.headless;

    if (!glContext_.Initialize(appCfg)) {
        return 1;
    }

    GLFWwindow* window = glContext_.Window();
    glfwSetWindowUserPointer(window, this);
    glfwSetScrollCallback(window, ScrollCallback);
    glfwSetKeyCallback(window, KeyCallback);

    shaders_.SetShaderRoot(ResolveShaderRoot());
    profiler_.Initialize();

    if (!renderer_.Initialize(shaders_, cli.width, cli.height)) {
        Logger::Instance().Error("SceneRenderer initialization failed");
        ShutdownAll();
        return 1;
    }

    ResetHeroCamera(true);
    if (!cli.headless) {
        camera_.SetLookTarget(glm::vec3(0.0f, 14.0f, 0.0f), 225.0f, 22.0f, 22.0f);
    }
    camera_.SetViewport(cli.width, cli.height);

    if (!helioRenderer_.Initialize(shaders_, cli.width, cli.height)) {
        Logger::Instance().Error("HelioclastRenderer initialization failed");
        ShutdownAll();
        return 1;
    }
    helioSim_.Initialize(cli.arena, cli.sandbox);
    hubPreviewHelioSim_.Initialize(0, true);
    cutsceneHelioSim_.Initialize(0, true);
    helioCamera_.SetPanBounds(95.0f);
    helioCamera_.SetScoutMinPitch(2.0f);
    helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
    helioCamera_.SetViewport(cli.width, cli.height);
    cutsceneCamera_.SetViewport(cli.width, cli.height);

    arcadeHub_.LoadProfile();
    arcadeHub_.SetActiveTab(cli.hubTab);
    if (cli.headless) {
        ApplyGraphicsQualityPreset(renderConfig_, GraphicsQuality::High);
    } else {
        if (arcadeHub_.Profile().savedGraphicsQuality >= 0 && arcadeHub_.Profile().savedGraphicsQuality <= 3) {
            ApplyGraphicsQualityPreset(renderConfig_, static_cast<GraphicsQuality>(arcadeHub_.Profile().savedGraphicsQuality));
        } else {
            const GraphicsQuality autoQ = DetectRecommendedQuality(glContext_.Vendor(), glContext_.Renderer());
            ApplyGraphicsQualityPreset(renderConfig_, autoQ);
            Logger::Instance().Info(
                std::string("Auto-detected Graphics Quality: ") + GraphicsQualityName(autoQ) +
                " (3D Scale " + std::to_string(static_cast<int>(std::lround(renderConfig_.renderScale * 100.0f))) +
                "%, CSM " + std::to_string(renderConfig_.csmResolution) + "px) for GPU: " + glContext_.Renderer());
        }
        if (arcadeHub_.Profile().hasSavedAudio) {
            renderConfig_.audioMuted = arcadeHub_.Profile().savedAudioMuted;
            renderConfig_.masterVolume = arcadeHub_.Profile().savedMasterVolume;
            renderConfig_.musicVolume = arcadeHub_.Profile().savedMusicVolume;
        }
    }
    story_.State().Load();
    story_.State().SyncToConfig(renderConfig_);
    cutsceneUi_.Initialize();
    if (cli.aiVision) showAiOverlay_ = true;
    if (cli.bossShowcase) {
        helioSim_.SpawnShowcaseBossRig();
        helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 142.0f, 34.0f, 44.0f);
    } else if (cli.aiMap && cli.gameMode == "helioclast") {
        helioSim_.GenerateAIArena(static_cast<uint32_t>(cli.seed), cli.sandbox);
        helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
    }
    showGameHud_ = !cli.headless; // Clean borderless captures in headless unless `hud on` / `menu on`!
    director_.Initialize(!cli.headless);
    if (cli.headless) {
        director_.StartLevel(cli.level, renderConfig_);
        director_.Tutorial().guidedActive = false;
    } else {
        director_.StartLevel(cli.level, renderConfig_);
        director_.ReturnToMenu(); // Launch interactively into polished Main Menu over live orbiting archipelago!
    }
    arcadeHub_.Profile().primordiaStars = std::max(arcadeHub_.Profile().primordiaStars, director_.TotalEarnedStars());

    if (cli.gameMode == "helioclast") {
        activeExp_ = ActiveExperience::Helioclast;
        helioSessionDirty_ = !cli.sandbox && !cli.bossShowcase;
    } else if (cli.gameMode == "hub") {
        activeExp_ = ActiveExperience::Hub;
    } else if (cli.gameMode == "primordia" || cli.headless || !cli.scriptPath.empty() || cli.level != "L01") {
        activeExp_ = ActiveExperience::Primordia;
    } else {
        activeExp_ = ActiveExperience::Hub;
    }
    currentSeed_ = (cli.seed != 42) ? cli.seed : director_.ActiveLevel().seed;
    ApplyCliOverrides(cli);
    if (cli.aiMap && activeExp_ == ActiveExperience::Primordia) {
        StartAIIslandAndRebuild(sim::IslandAIStyle::Balanced);
        FocusCameraOnLevelStart();
        showGameHud_ = true;
    } else if (cli.sandbox && activeExp_ == ActiveExperience::Primordia) {
        StartSandboxAndRebuild(sim::IslandArchetype::CanyonWaterfalls, currentSeed_);
        FocusCameraOnLevelStart();
        showGameHud_ = !cli.headless;
    } else {
        renderer_.RebuildIsland(currentSeed_, !renderConfig_.closedBasinMode, director_.ActiveLevel().archetype);
        director_.OnIslandRebuilt(renderer_.Heightfield(), renderConfig_);
        naturePodCooldowns_.assign(renderer_.Heightfield().stats.naturePods.size(), 0.0f);
        renderer_.UpdateAnimatedAgents(
            director_.Villagers().PackedGpuAgents(),
            director_.Villagers().DrawRanges(),
            director_.Villagers().Totems());
    }
    inspector_.Initialize(window);
    audio_.Initialize(cli.headless);
    if (!cli.headless) {
        if (activeExp_ == ActiveExperience::Helioclast) ApplyHelioclastStoryPerks(false);
        else if (activeExp_ == ActiveExperience::Primordia) ApplyPrimordiaStoryPerks(false);
    }
    if (cli.initialCutscene >= 0) {
        BeginStoryCutscene(cli.initialCutscene, 0, true);
    }
    if (cli.startScoutPov) {
        ToggleScoutPov();
    }
    if (cliCineDemo_ == 1 && activeExp_ == ActiveExperience::Primordia) {
        StartPrimordiaIntroCinematic(cli.headless, true);
    } else if (cliCineDemo_ == 2 && activeExp_ == ActiveExperience::Helioclast) {
        if (!helioSim_.ActiveBoss()) {
            helioSim_.SpawnBossNow();
        }
        glm::vec2 bPos(0.0f, -40.0f);
        if (const auto* b = helioSim_.ActiveBoss()) bPos = b->posXZ;
        StartHelioBossCinematic(bPos, cli.headless, true);
    }

    harness::ScriptRunner scriptRunner;
    if (!cli.scriptPath.empty()) {
        if (!scriptRunner.LoadFromFile(cli.scriptPath)) {
            Logger::Instance().Error("Failed to load harness script: " + cli.scriptPath);
            ShutdownAll();
            return 1;
        }
        Logger::Instance().Info("Loaded harness script: " + cli.scriptPath +
                                " (" + std::to_string(scriptRunner.CommandCount()) + " commands)");
    }

    if (!cli.recordPath.empty()) {
        if (recorder_.StartRecording(cli.recordPath, currentSeed_)) {
            Logger::Instance().Info("Recording deterministic replay to: " + cli.recordPath);
        }
    }

    std::vector<std::string> capturedScreenshots;
    size_t nextCaptureIdx = 0;

    double prevWallTime = glfwGetTime();

    while (!glContext_.ShouldClose()) {
        double now = glfwGetTime();
        double rawDt = std::clamp(now - prevWallTime, 0.0, 0.1);
        prevWallTime = now;

        glContext_.PollEvents();

        int fbW = glContext_.FramebufferWidth();
        int fbH = glContext_.FramebufferHeight();
        if (fbW <= 0 || fbH <= 0) {
            if (cli.headless) {
                fbW = std::max(64, cli.width);
                fbH = std::max(64, cli.height);
            } else {
                if (audio_.IsRunning()) {
                    audio::AudioTelemetry silent;
                    silent.masterVolume = 0.0f;
                    silent.musicVolume = 0.0f;
                    audio_.UpdateTelemetry(silent);
                }
                glfwWaitEventsTimeout(0.05);
                prevWallTime = glfwGetTime();
                continue;
            }
        }

        if (!cli.headless) {
            hotReloadPollTimer_ += rawDt;
            if (hotReloadPollTimer_ >= 0.5) {
                hotReloadPollTimer_ = 0.0;
                shaders_.HotReloadModified(false);
            }
        }
        if (requestReloadShaders_) {
            requestReloadShaders_ = false;
            shaders_.HotReloadModified(true);
        }
        if (requestResetHero_) {
            requestResetHero_ = false;
            if (activeExp_ == ActiveExperience::Helioclast) {
                scoutPovActive_ = false;
                renderConfig_.scoutPovActive = false;
                helioCamera_.SetScoutMode(false);
                inGameCine_.active = false;
                helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
            } else {
                ResetHeroCamera(false);
            }
        }
        if (requestTsunamiKey_) {
            requestTsunamiKey_ = false;
            if (activeExp_ == ActiveExperience::Primordia) {
                renderer_.Fluid().TriggerTsunami(3, 8.2f, 135); // Dramatic 3-stage Soliton tsunami rolling into the southern bay!
            }
        }
        if (requestFloodKey_) {
            requestFloodKey_ = false;
            if (activeExp_ == ActiveExperience::Primordia) {
                const auto& sp = renderer_.Heightfield().stats.springSpot;
                renderer_.Fluid().QueueWaterDrop(sp.x, sp.z, 12.0f, 3.8f);
            }
        }
        if (pendingPowerSlot_ >= 0) {
            int slot = pendingPowerSlot_;
            pendingPowerSlot_ = -1;
            armedPowerSlot_ = -1;
            if (activeExp_ == ActiveExperience::Primordia
                && director_.Mode() == game::GameMode::Playing
                && !cutsceneUi_.IsCutsceneOpen()
                && !inGameCine_.active) {
                if (timeStep_.IsPaused()) timeStep_.SetPaused(false);
                const auto& bs = breath_.State();
                if (director_.TriggerTotemPower(slot, bs.cursorXZ.x, bs.cursorXZ.y, renderConfig_)) {
                    audio_.TriggerChime(false);
                }
            }
        }
        if (pendingDemoPreset_ != 0) {
            int p = pendingDemoPreset_;
            pendingDemoPreset_ = 0;
            ActivateDemoPreset(p);
            prevWallTime = glfwGetTime();
        }

        // Execute scheduled script commands on this tick
        if (!scriptRunner.Empty()) {
            auto due = scriptRunner.AdvanceTick();
            if (!due.empty()) {
                ExecuteScriptCommands(due, cli, capturedScreenshots);
            }
        }

        // =====================================================================
        // REAL-TIME 3D MOTION STORY CUTSCENE THEATER (100% Isolated from HUD!)
        // =====================================================================
        if (cutsceneUi_.IsCutsceneOpen()) {
            if (cli.headless) {
                timeStep_.StepDeterministicTick();
            } else {
                timeStep_.BeginFrame(rawDt);
                while (timeStep_.ConsumeTick()) {}
            }
            const float cdt = cli.headless ? static_cast<float>(TimeStep::kFixedDt) : static_cast<float>(rawDt);
            story::CutsceneActions cutAct{};
            RenderLiveStoryCutscene(cdt, fbW, fbH, cli.headless, cutAct);

            while (nextCaptureIdx < cli.captureTicks.size() && timeStep_.TickCount() >= cli.captureTicks[nextCaptureIdx]) {
                uint64_t capTick = cli.captureTicks[nextCaptureIdx++];
                std::filesystem::path outPath = std::filesystem::path(cli.outDir) / ("tick_" + std::to_string(capTick) + ".png");
                if (harness::CaptureBackbufferToPng(fbW, fbH, outPath)) {
                    capturedScreenshots.push_back(outPath.string());
                }
            }
            MaybeCaptureSequenceFrame(cli, fbW, fbH, true, capturedScreenshots);

            if (cutAct.finished || cutAct.skipped) {
                FinishStoryCutscene(cutAct, cli.headless);
                prevWallTime = glfwGetTime();
            }
            glContext_.SwapBuffers();
            if (cli.ticks > 0 && timeStep_.TickCount() >= cli.ticks) break;
            continue;
        }

        // =====================================================================
        // EXPERIENCE HUB (AETHERIA Command Console over Live 3D Backdrop)
        // =====================================================================
        if (activeExp_ == ActiveExperience::Hub) {
            if (cli.headless) {
                timeStep_.StepDeterministicTick();
            } else {
                timeStep_.BeginFrame(rawDt);
                while (timeStep_.ConsumeTick()) {}
            }
            const float cdt = cli.headless ? static_cast<float>(TimeStep::kFixedDt) : static_cast<float>(rawDt);
            StepCinematicAtmosphere(cdt, cli.headless);

            const bool previewPrimordia = (arcadeHub_.HighlightedExperience() == 1);
            const bool hangarPrimPreview = (arcadeHub_.ActiveTab() == 2 && previewPrimordia);
            if (hangarPrimPreview && !hangPreviewWasPrim_) {
                camera_.SetScoutMode(true);
                camera_.SetLookTarget(glm::vec3(0.0f, 64.0f, 75.0f), 11.0f, 18.0f, 2.0f);
                hangPreviewWasPrim_ = true;
            } else if (!hangarPrimPreview && hangPreviewWasPrim_) {
                camera_.SetScoutMode(false);
                camera_.SetLookTarget(glm::vec3(0.0f, 14.0f, 0.0f), 225.0f, 22.0f, 22.0f);
                hangPreviewWasPrim_ = false;
            }

            const float rScale = std::clamp(renderConfig_.renderScale, 0.50f, 1.0f);
            const int rw = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbW) * rScale)));
            const int rh = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbH) * rScale)));
            if (previewPrimordia) {
                renderer_.Resize(rw, rh);
                camera_.SetViewport(fbW, fbH);
                if (hangarPrimPreview) {
                    camera_.Orbit(cdt * 9.0f, 0.0f);
                    camera_.Update(cdt);
                    game::BreathState previewBs{};
                    previewBs.carried = game::BreathMaterial::None;
                    previewBs.fill = 0.0f;
                    previewBs.radius = 0.0f; // Hides ground ring & ribbon -> clean floating 3D Core showcase!
                    std::array<glm::vec3, 16> emptyRib{};
                    renderer_.SetBreathVisual(true, previewBs, glm::vec3(0.0f, 64.0f, 75.0f), 2.35f, emptyRib);
                } else {
                    camera_.Orbit(cdt * 5.0f, 0.0f);
                    camera_.Update(cdt);
                    game::BreathState hiddenBs{};
                    std::array<glm::vec3, 16> emptyRib{};
                    renderer_.SetBreathVisual(false, hiddenBs, glm::vec3(0.0f), 1.0f, emptyRib);
                }
                profiler_.BeginFrame();
                renderer_.RenderFrame(camera_, renderConfig_, timeStep_.SimTime(), shaders_, profiler_);
                profiler_.EndFrame();
            } else {
                hubPreviewHelioSim_.StepTick(cdt * 0.25f, -1, true);
                helioRenderer_.Resize(rw, rh);
                renderer_.PostFx().Resize(rw, rh);
                helioCamera_.SetViewport(fbW, fbH);
                helioCamera_.Orbit(cdt * 8.0f, 0.0f);
                helioCamera_.Update(cdt);
                helioRenderer_.RenderFrame(hubPreviewHelioSim_, helioCamera_, renderConfig_, timeStep_.SimTime(), shaders_, renderer_.PostFx(), nullptr);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, fbW, fbH);
            glDisable(GL_DEPTH_TEST);
            glClearColor(0.03f, 0.04f, 0.06f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            if (previewPrimordia) renderer_.BlitLdrToSwapchain(fbW, fbH);
            else helioRenderer_.BlitLdrToSwapchain(fbW, fbH);

            inspector_.BeginFrame();
            hub::HubActions hubAct = arcadeHub_.Draw(renderConfig_, story_.State(), inspector_.Fonts(), director_.NextUnclearedLevelIndex());
            inspector_.EndFrame();

            if (hubAct.playStoryPrologue) {
                BeginStoryCutscene(0, 1, false);
                audio_.TriggerChime(false);
            }
            if (hubAct.newStoryFromStart) {
                story_.State().prologueSeen = false;
                story_.State().act2TwistSeen = false;
                story_.State().orbitalIntroSeen = false;
                story_.State().bossIntroSeen = false;
                story_.State().epilogueSeen = false;
                story_.State().act1Choice = 0;
                story_.State().act2Choice = 0;
                if (!cli.headless) story_.State().Save();
                director_.ResetProgress();
                helioSim_.Initialize(0, false);
                helioRecordedBosses_ = 0;
                helioSessionDirty_ = false;
                hud_.ResetTransientState(true);
                helioHud_.ResetTransientState(true);
                arcadeHub_.Profile().primordiaStars = 0;
                arcadeHub_.Profile().helioBestWave = 0;
                arcadeHub_.Profile().helioBossesDefeated = 0;
                arcadeHub_.Profile().helioHighScore = 0;
                if (!cli.headless) arcadeHub_.SaveProfile();
                BeginStoryCutscene(0, 1, false);
                audio_.TriggerChime(false);
            }
            if (hubAct.continueStory) {
                const int nextSec = std::clamp(director_.NextUnclearedLevelIndex(), 0, 12);
                const bool act1Done = (nextSec >= 5);
                const bool act2Done = (arcadeHub_.Profile().helioBossesDefeated >= 1 || arcadeHub_.Profile().helioBestWave >= 5);
                const bool storyDone = story_.State().epilogueSeen || (nextSec >= 12 && act2Done);
                if (storyDone) {
                    BeginStoryCutscene(4, 0, true);
                } else if (!act1Done) {
                    char lid[16];
                    std::snprintf(lid, sizeof(lid), "L%02d", nextSec + 1);
                    hubAct.launchPrimordia = true;
                    hubAct.primordiaLevel = lid;
                } else if (!act2Done) {
                    if (!story_.State().act2TwistSeen) {
                        story_.State().act2TwistSeen = true;
                        if (!cli.headless) story_.State().Save();
                        BeginStoryCutscene(1, 2, false);
                    } else {
                        hubAct.launchHelioclast = true;
                        hubAct.helioArena = 0;
                    }
                } else {
                    char lid[16];
                    std::snprintf(lid, sizeof(lid), "L%02d", std::min(nextSec + 1, 12));
                    hubAct.launchPrimordia = true;
                    hubAct.primordiaLevel = lid;
                }
                audio_.TriggerChime(false);
            }
            if (hubAct.replayCutsceneId >= 0) {
                BeginStoryCutscene(hubAct.replayCutsceneId, 0, true);
                audio_.TriggerChime(false);
            }
            if (hubAct.setDecisionAct == 1 && hubAct.setDecisionChoice > 0) {
                story_.State().act1Choice = hubAct.setDecisionChoice;
                if (!cli.headless) story_.State().Save();
                audio_.TriggerLaserSnap();
            } else if (hubAct.setDecisionAct == 2 && hubAct.setDecisionChoice > 0) {
                story_.State().act2Choice = hubAct.setDecisionChoice;
                if (!cli.headless) story_.State().Save();
                audio_.TriggerLaserSnap();
            }
            if (hubAct.customizationChanged) {
                story_.State().SyncFromConfig(renderConfig_);
                if (!cli.headless) story_.State().Save();
                audio_.TriggerLaserSnap();
            }

            if (audio_.IsRunning()) {
                audio::AudioTelemetry at;
                at.musicMode = 0;
                at.surfIntensity = 0.0f;
                at.musicVolume = renderConfig_.musicVolume;
                at.masterVolume = renderConfig_.audioMuted ? 0.0f : renderConfig_.masterVolume;
                audio_.UpdateTelemetry(at);
            }

            if (hubAct.launchHelioclast) {
                LaunchHelioclastSession(
                    hubAct.helioArena, hubAct.helioSandbox, hubAct.helioBossShowcase,
                    hubAct.helioAiArena, cli.headless, true);
                prevWallTime = glfwGetTime();
            } else if (hubAct.launchPrimordia) {
                if (hubAct.primordiaDemoPreset != 0) {
                    ResetTransientSessionState();
                    hangPreviewWasPrim_ = false;
                    renderConfig_.inspectorOpen = false;
                    activeExp_ = ActiveExperience::Primordia;
                    director_.SetMode(game::GameMode::Playing);
                    ActivateDemoPreset(hubAct.primordiaDemoPreset);
                    ApplyPrimordiaStoryPerks(cli.headless);
                } else if (hubAct.primordiaAiIslandStyle >= 0) {
                    ResetTransientSessionState();
                    hangPreviewWasPrim_ = false;
                    renderConfig_.inspectorOpen = false;
                    activeExp_ = ActiveExperience::Primordia;
                    StartAIIslandAndRebuild(static_cast<sim::IslandAIStyle>(std::clamp(hubAct.primordiaAiIslandStyle, 0, 2)));
                    FocusCameraOnLevelStart();
                    TriggerVisorAwakening("VERIDIA SURFACE // AI SECTOR", cli.headless);
                } else if (hubAct.primordiaSandbox) {
                    ResetTransientSessionState();
                    hangPreviewWasPrim_ = false;
                    renderConfig_.inspectorOpen = false;
                    activeExp_ = ActiveExperience::Primordia;
                    static constexpr sim::IslandArchetype kArchs[4] = {
                        sim::IslandArchetype::CanyonWaterfalls,
                        sim::IslandArchetype::TwinCalderas,
                        sim::IslandArchetype::AtollLagoon,
                        sim::IslandArchetype::CraterCitadel
                    };
                    auto arch = (hubAct.primordiaSandboxArchetype >= 0 && hubAct.primordiaSandboxArchetype < 4)
                              ? kArchs[hubAct.primordiaSandboxArchetype]
                              : sim::IslandArchetype::CanyonWaterfalls;
                    StartSandboxAndRebuild(arch, currentSeed_);
                    ApplyPrimordiaStoryPerks(cli.headless);
                    FocusCameraOnLevelStart();
                    TriggerVisorAwakening("VERIDIA SURFACE // SANDBOX", cli.headless);
                } else if (hubAct.primordiaCampaignMap) {
                    ResetTransientSessionState();
                    hangPreviewWasPrim_ = false;
                    renderConfig_.inspectorOpen = false;
                    activeExp_ = ActiveExperience::Primordia;
                    director_.SetMode(game::GameMode::MainMenu);
                    showCampaignMap_ = true;
                } else {
                    LaunchPrimordiaSector(hubAct.primordiaLevel, cli.headless, false);
                }
                prevWallTime = glfwGetTime();
            } else if (hubAct.openHelioInspector) {
                FlushProfileStats(false);
                ResetTransientSessionState();
                hangPreviewWasPrim_ = false;
                helioRecordedBosses_ = 0;
                helioSessionDirty_ = false;
                helioRenderer_.ClearParticles();
                helioSim_.Initialize(0, true);
                helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
                activeExp_ = ActiveExperience::Helioclast;
                renderConfig_.inspectorOpen = true;
                prevWallTime = glfwGetTime();
            } else if (hubAct.openInspector) {
                ResetTransientSessionState();
                hangPreviewWasPrim_ = false;
                StartSandboxAndRebuild(sim::IslandArchetype::VolcanicCove, currentSeed_);
                ResetHeroCamera(true);
                activeExp_ = ActiveExperience::Primordia;
                renderConfig_.inspectorOpen = true;
                prevWallTime = glfwGetTime();
            } else if (hubAct.quitApp) {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }

            while (nextCaptureIdx < cli.captureTicks.size() && timeStep_.TickCount() >= cli.captureTicks[nextCaptureIdx]) {
                uint64_t capTick = cli.captureTicks[nextCaptureIdx++];
                std::filesystem::path outPath = std::filesystem::path(cli.outDir) / ("tick_" + std::to_string(capTick) + ".png");
                if (harness::CaptureBackbufferToPng(fbW, fbH, outPath)) {
                    capturedScreenshots.push_back(outPath.string());
                }
            }
            MaybeCaptureSequenceFrame(cli, fbW, fbH, true, capturedScreenshots);
            glContext_.SwapBuffers();
            if (cli.ticks > 0 && timeStep_.TickCount() >= cli.ticks) break;
            continue;
        }

        // =====================================================================
        // GAME #2: HELIOCLAST: PRISM FOUNDRY
        // =====================================================================
        if (activeExp_ == ActiveExperience::Helioclast) {
            if (!renderConfig_.inspectorOpen) {
                const float rScale = std::clamp(renderConfig_.renderScale, 0.50f, 1.0f);
                const int rw = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbW) * rScale)));
                const int rh = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbH) * rScale)));
                helioRenderer_.Resize(rw, rh);
                renderer_.PostFx().Resize(rw, rh);
                helioCamera_.SetViewport(fbW, fbH);
            }
            const float helioCdt = cli.headless ? static_cast<float>(TimeStep::kFixedDt) : static_cast<float>(rawDt);
            if (inGameCine_.active && inGameCine_.kind == 2) {
                StepInGameCinematic(helioCdt);
            } else {
                helioCamera_.Update(helioCdt);
            }
            StepCinematicAtmosphere(helioCdt, cli.headless);
            if (std::abs(scriptOrbitYaw_) > 1e-5f || std::abs(scriptOrbitPitch_) > 1e-5f || std::abs(scriptOrbitDist_) > 1e-5f) {
                helioCamera_.Orbit(scriptOrbitYaw_, scriptOrbitPitch_);
                if (std::abs(scriptOrbitDist_) > 1e-5f) {
                    helioCamera_.Zoom(scriptOrbitDist_);
                }
            }
            profiler_.BeginFrame();

            auto stepHelio = [&]() {
                if (showHelpModal_ || cutsceneUi_.IsCutsceneOpen()) return;
                // Freeze combat during 3D Boss Entrance flyover while keeping optical beams & slow-mo particles alive!
                const float fdt = static_cast<float>(TimeStep::kFixedDt) * (inGameCine_.active ? 0.25f : 1.0f);
                const int manualAimId = helioDraggingAim_ ? helioSim_.SelectedConstructId() : -1;
                auto hOut = helioSim_.StepTick(fdt, manualAimId, inGameCine_.active);
                helioRenderer_.SpawnParticles(hOut.particles);
                if (helioSim_.Mode() == helioclast::HelioMode::Playing && !helioSim_.IsRelicDraftOpen()) {
                    helioRenderer_.StepParticles(inGameCine_.active ? (fdt * 1.8f) : fdt);
                }
                if (hOut.trauma > 0.01f) helioCamera_.AddTrauma(hOut.trauma);
                if (hOut.reactionTriggeredKind >= 0) audio_.TriggerReactionPulse(hOut.reactionTriggeredKind);
                if (hOut.novaTriggered || hOut.orbitalStrikeFired || hOut.heartDamaged || hOut.gameOver) {
                    audio_.TriggerImpactBoom();
                }
                if (hOut.enemyKilled) audio_.TriggerEnemyShatter();
                if (hOut.waveCleared || hOut.bossDefeated || hOut.victory) audio_.TriggerChime(true);
                if (!cli.headless) {
                    if (helioSim_.Wave() != helioLastCommWave_ && helioSim_.WaveActive()) {
                        helioLastCommWave_ = helioSim_.Wave();
                        helioBossCinePlayedForWave_ = false;
                        if (helioLastCommWave_ == 1) {
                            story_.PushComm(story::Speaker::LUX7, "LUX-7 // WAVE 01 CONTACT",
                                "Directorate interceptors inbound! Cross Red + Blue beams for Thermal-Shock blasts.", 5.8f, false);
                        } else if (helioLastCommWave_ == 3) {
                            story_.PushComm(story::Speaker::AEGIS, "A.E.G.I.S. // SPECTRUM ADAPTATION",
                                "Phase Wraiths deployed. Your rogue mirrors cannot protect Veridia forever, LUX-7.", 6.0f, true);
                        } else if (helioLastCommWave_ == 8) {
                            story_.PushComm(story::Speaker::Pathfinder, "CMDR. RAYA // VERIDIA SURFACE",
                                "LUX-7, we can see your prism array blazing through the ash clouds! Hold the orbit!", 6.2f, false);
                        } else if (helioLastCommWave_ == 12) {
                            story_.PushComm(story::Speaker::KAI0, "KAI-0 // TWIN-FRONT SYNC",
                                "Surface levees holding, LUX-7. Diverting geothermal relay energy to your Solar Heart!", 6.2f, false);
                        } else if (helioLastCommWave_ == 18) {
                            story_.PushComm(story::Speaker::AEGIS, "A.E.G.I.S. // FINAL PURGE PROTOCOL",
                                "Maximum fleet commitment authorized. Both rogue units will be decommissioned.", 6.5f, true);
                        }
                    }
                    if (const auto* boss = helioSim_.ActiveBoss()) {
                        if (!helioBossCommSent_) {
                            helioBossCommSent_ = true;
                            story_.PushComm(story::Speaker::AEGIS, "A.E.G.I.S. // ECLIPSE SOVEREIGN",
                                "Dreadnought online. Match its shifting shield color or watch the Solar Heart shatter.", 6.8f, true);
                        }
                        if (!helioBossCinePlayedForWave_ && !helioSim_.IsSandbox() && !helioSim_.IsBossShowcase() && !renderConfig_.inspectorOpen) {
                            helioBossCinePlayedForWave_ = true;
                            if (!story_.State().bossIntroSeen) {
                                story_.State().bossIntroSeen = true;
                                story_.State().Save();
                                // First Eclipse Sovereign encounter: play Live 3D Cutscene 3 (+ Act II Decision), then chain 3D Boss Flyover!
                                BeginStoryCutscene(3, 4, false);
                            } else {
                                StartHelioBossCinematic(boss->posXZ, false);
                            }
                        }
                    } else {
                        helioBossCommSent_ = false;
                    }
                    if (hOut.bossDefeated) {
                        helioBossCommSent_ = false;
                        FlushProfileStats(true);
                        story_.PushComm(story::Speaker::LUX7, "LUX-7 // ACT II SOVEREIGN SHATTERED",
                            "Eclipse hull neutralized! Act III is now open on Veridia (Sectors L06-L12) - press [Esc] to advance or keep pushing to Wave 20!", 7.8f, false);
                    }
                    if (hOut.victory) {
                        FlushProfileStats(true);
                        if (!story_.State().epilogueSeen && director_.NextUnclearedLevelIndex() >= 12) {
                            story_.State().epilogueSeen = true;
                            story_.State().Save();
                            BeginStoryCutscene(4, 0, false);
                        }
                    }
                }
            };
            if (cli.headless) {
                timeStep_.StepDeterministicTick();
                stepHelio();
            } else {
                timeStep_.BeginFrame(rawDt);
                int maxT = 4;
                while (maxT-- > 0 && timeStep_.ConsumeTick()) stepHelio();
                timeStep_.ClampAccumulator();
            }

            helioclast::HelioRenderOverlay overlay;
            if (!renderConfig_.inspectorOpen && helioSim_.Mode() == helioclast::HelioMode::Playing && !showHelpModal_ && !helioSim_.IsRelicDraftOpen()) {
                if (helioDraggingConstructId_ >= 0 && helioDragExceededDeadzone_) {
                    overlay.showNoBuildZones = true;
                }
                if (helioPlacementKind_ >= 0 && helioHoverValid_) {
                    overlay.showGhost = true;
                    overlay.showNoBuildZones = true;
                    overlay.ghostKind = static_cast<helioclast::ConstructKind>(helioPlacementKind_);
                    overlay.ghostPosXZ = helioHoverXZ_;
                    overlay.ghostYaw = helioPlacementYaw_;
                    overlay.ghostValid = helioSim_.CanPlaceAt(helioHoverXZ_);
                    helioSim_.PreviewPlacementOptics(overlay.ghostKind, overlay.ghostPosXZ, overlay.ghostYaw, overlay.previewBeams);
                } else if (const auto* sel = helioSim_.FindConstruct(helioSim_.SelectedConstructId())) {
                    glm::vec2 aimPt(0.0f);
                    if (helioSim_.ComputeAimHandlePosXZ(*sel, aimPt)) {
                        overlay.showAimHandle = true;
                        overlay.aimHandlePosXZ = aimPt;
                    }
                }
            }

            helioRenderer_.RenderFrame(helioSim_, helioCamera_, renderConfig_, timeStep_.SimTime(), shaders_, renderer_.PostFx(), &profiler_, &overlay);

            if (audio_.IsRunning()) {
                const bool helioMutedState = timeStep_.IsPaused()
                    || helioSim_.Mode() != helioclast::HelioMode::Playing
                    || showHelpModal_
                    || helioSim_.IsRelicDraftOpen();
                audio::AudioTelemetry at;
                at.musicMode = 2;
                at.surfIntensity = 0.0f;
                at.lavaIntensity = 0.0f;
                at.steamIntensity = (!helioMutedState && helioSim_.SolarFlareTimer() > 0.1f) ? 0.35f : 0.0f;
                at.combatIntensity = helioMutedState
                    ? 0.05f
                    : ((helioSim_.ActiveBoss() != nullptr) ? 1.0f : (helioSim_.WaveActive() ? 0.58f : 0.10f));
                at.musicVolume = renderConfig_.musicVolume;
                at.masterVolume = renderConfig_.audioMuted ? 0.0f : renderConfig_.masterVolume;
                audio_.UpdateTelemetry(at);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, fbW, fbH);
            glDisable(GL_DEPTH_TEST);
            glClearColor(0.02f, 0.03f, 0.05f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            if (!renderConfig_.inspectorOpen) {
                helioRenderer_.BlitLdrToSwapchain(fbW, fbH);
            }

            inspector_.BeginFrame();
            auto uiAct = inspector_.DrawHelioclast(helioSim_, helioRenderer_, helioCamera_, renderConfig_, timeStep_, glContext_, profiler_, shaders_);
            auto ghostStatus = (helioPlacementKind_ >= 0 && helioHoverValid_)
                ? helioSim_.CheckPlacement(helioHoverXZ_)
                : helioclast::PlacementStatus::Valid;
            helioclast::HelioHudActions hAct{};
            const bool helioVisorBlock = visorActive_ && renderConfig_.visorOpen < 0.85f;
            const bool helioCanAdvanceAct3 = !helioSim_.IsSandbox() && !helioSim_.IsBossShowcase()
                && (arcadeHub_.Profile().helioBossesDefeated >= 1 || helioSim_.BossesDefeated() >= 1 || helioSim_.BestWaveReached() >= 5)
                && (director_.NextUnclearedLevelIndex() < 12);
            bool helioCineSkip = false;
            if (!cutsceneUi_.IsCutsceneOpen() && !inGameCine_.active && !helioVisorBlock) {
                hAct = helioHud_.Draw(helioSim_, helioCamera_, renderConfig_, timeStep_, inspector_.Fonts(),
                                      helioPlacementKind_, showAiOverlay_, ghostStatus, helioHoverXZ_, helioHoverValid_,
                                      showHelpModal_, showGameHud_, helioCanAdvanceAct3);
            } else if (inGameCine_.active && !cutsceneUi_.IsCutsceneOpen() && (!visorActive_ || renderConfig_.visorOpen >= 0.90f)) {
                float cineProg = std::clamp(inGameCine_.elapsed / std::max(inGameCine_.duration, 0.1f), 0.0f, 1.0f);
                helioCineSkip = cutsceneUi_.DrawInGameCinematicOverlay(
                    cineProg, inGameCine_.beatElapsed, inGameCine_.activeBeat,
                    static_cast<int>(inGameCine_.beats.size()), inGameCine_.speaker,
                    inGameCine_.speakerTag.c_str(), inGameCine_.subtitle.c_str(),
                    inGameCine_.isHostile, static_cast<float>(timeStep_.SimTime()), inspector_.Fonts(),
                    BuildCutsceneAudioState());
            }
            if (!cutsceneUi_.IsCutsceneOpen() && renderConfig_.visorOpen < 0.995f) {
                cutsceneUi_.DrawVisorBootOverlay(renderConfig_.visorOpen, visorTheaterLabel_.c_str(),
                                                 static_cast<float>(timeStep_.SimTime()), inspector_.Fonts());
            }
            bool helioCommDismissed = false;
            if (!renderConfig_.inspectorOpen && !cutsceneUi_.IsCutsceneOpen() && !inGameCine_.active
                && !helioVisorBlock && !showHelpModal_ && !helioHud_.IsAudioPopoverOpen()
                && !helioSim_.IsRelicDraftOpen() && helioSim_.Mode() == helioclast::HelioMode::Playing && showGameHud_) {
                float commTopY = (helioSim_.SelectedConstructId() >= 0) ? 430.0f : 122.0f;
                cutsceneUi_.DrawHoloComms(story_.ActiveComm(), static_cast<float>(timeStep_.SimTime()),
                                          inspector_.Fonts(), commTopY, helioCommDismissed, audio_.VoiceLevel());
            }
            if (helioCommDismissed) story_.DismissActiveComm();
            inspector_.EndFrame();
            profiler_.EndFrame();
            if (helioCineSkip) {
                EndInGameCinematic(true);
            }

            if (renderConfig_.inspectorOpen && uiAct.desiredViewportWidth >= 64 && uiAct.desiredViewportHeight >= 64) {
                helioRenderer_.Resize(uiAct.desiredViewportWidth, uiAct.desiredViewportHeight);
                helioCamera_.SetViewport(uiAct.desiredViewportWidth, uiAct.desiredViewportHeight);
            }
            if (uiAct.requestExitInspector) {
                renderConfig_.inspectorOpen = false;
            }
            if (uiAct.requestReturnToHub) {
                hAct.returnToHub = true;
            }
            if (uiAct.requestHelioSwitchArena >= 0) {
                hAct.switchArena = uiAct.requestHelioSwitchArena;
            }
            if (uiAct.requestHelioBossShowcase) {
                FlushProfileStats(false);
                ResetTransientSessionState();
                helioRecordedBosses_ = 0;
                helioSessionDirty_ = false;
                helioRenderer_.ClearParticles();
                helioSim_.SpawnShowcaseBossRig();
                helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 142.0f, 34.0f, 44.0f);
                ApplyHelioclastStoryPerks(cli.headless);
            }

            if (hAct.selectPlacementKind == -2) helioPlacementKind_ = -1;
            else if (hAct.selectPlacementKind >= 0) helioPlacementKind_ = hAct.selectPlacementKind;
            if (hAct.upgradePath >= 0 && helioSim_.SelectedConstructId() >= 0) {
                if (helioSim_.UpgradeConstruct(helioSim_.SelectedConstructId(), hAct.upgradePath)) audio_.TriggerLaserSnap();
            }
            if (hAct.cycleTargetMode && helioSim_.SelectedConstructId() >= 0) {
                if (const auto* sel = helioSim_.FindConstruct(helioSim_.SelectedConstructId())) {
                    int nextM = (static_cast<int>(sel->targetMode) + 1) % 3;
                    helioSim_.SetConstructTargetMode(sel->id, static_cast<helioclast::TargetPriority>(nextM));
                    audio_.TriggerLaserSnap();
                }
            }
            if (hAct.sellSelected && helioSim_.SelectedConstructId() >= 0) {
                helioSim_.SellConstruct(helioSim_.SelectedConstructId());
                audio_.TriggerLaserSnap();
            }
            if (std::abs(hAct.rotateSelectedDelta) > 1e-4f && helioSim_.SelectedConstructId() >= 0) {
                helioSim_.RotateConstruct(helioSim_.SelectedConstructId(), hAct.rotateSelectedDelta);
            }
            if (hAct.setSelectedYawDeg > -1000.0f && helioSim_.SelectedConstructId() >= 0) {
                helioSim_.SetConstructYaw(helioSim_.SelectedConstructId(), hAct.setSelectedYawDeg * (3.14159265f / 180.0f));
            }
            if (hAct.setSunAngleDeg > -1000.0f) helioSim_.SetSunAngleDeg(hAct.setSunAngleDeg);
            if (hAct.triggerSolarFlare) helioPendingFlare_ = true;
            if (hAct.triggerChromaticNova) helioPendingNova_ = true;
            if (hAct.triggerOrbitalStrike) helioPendingOrbital_ = true;
            if (hAct.triggerOrbitalStrikeFromHud) helioPendingOrbitalFromHud_ = true;
            if (hAct.startNextWave) {
                timeStep_.SetPaused(false);
                if (helioSim_.StartNextWave()) audio_.TriggerLaserSnap();
            }
            if (hAct.toggleAutoStart) helioSim_.SetAutoStartWaves(!helioSim_.AutoStartWaves());
            if (hAct.spawnBoss) {
                timeStep_.SetPaused(false);
                helioSim_.SpawnBossNow();
            }
            if (hAct.clearArena) helioSim_.ClearArenaConstructs();
            if (hAct.switchArena >= 0) {
                FlushProfileStats(false);
                ResetTransientSessionState();
                helioRecordedBosses_ = 0;
                helioSessionDirty_ = !helioSim_.IsSandbox();
                helioRenderer_.ClearParticles();
                helioSim_.Initialize(hAct.switchArena, helioSim_.IsSandbox());
                helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
                ApplyHelioclastStoryPerks(cli.headless);
            }
            if (hAct.toggleScoutPov) {
                ToggleScoutPov();
            }
            if (hAct.toggleSimPause) timeStep_.TogglePaused();
            if (hAct.setTimeScale > 0.0f) { timeStep_.SetPaused(false); timeStep_.SetTimeScale(hAct.setTimeScale); }
            if (hAct.togglePauseModal) { ClearInteractiveDragState(); helioSim_.TogglePause(); }
            if (hAct.toggleHelpModal) { showHelpModal_ = !showHelpModal_; if (showHelpModal_) ClearInteractiveDragState(); }
            if (hAct.continueEndless) {
                helioSim_.ContinueEndless();
                audio_.TriggerChime(true);
            }
            if (hAct.returnToAct3) {
                FlushProfileStats(true);
                helioRenderer_.ClearParticles();
                const int nextSec = std::clamp(director_.NextUnclearedLevelIndex(), 5, 11);
                char lid[16];
                std::snprintf(lid, sizeof(lid), "L%02d", nextSec + 1);
                LaunchPrimordiaSector(lid, cli.headless, false);
                prevWallTime = glfwGetTime();
            }
            if (hAct.restartGame) {
                FlushProfileStats(false);
                ResetTransientSessionState();
                helioRecordedBosses_ = 0;
                helioRenderer_.ClearParticles();
                if (helioSim_.IsBossShowcase()) {
                    helioSessionDirty_ = false;
                    helioSim_.SpawnShowcaseBossRig();
                    helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 142.0f, 34.0f, 44.0f);
                } else if (helioSim_.IsAIArena()) {
                    helioSessionDirty_ = !helioSim_.IsSandbox();
                    helioSim_.GenerateAIArena(helioSim_.AIArenaSeed(), helioSim_.IsSandbox());
                    helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
                } else {
                    helioSessionDirty_ = !helioSim_.IsSandbox();
                    helioSim_.Initialize(helioSim_.ArenaIndex(), helioSim_.IsSandbox());
                    helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
                }
                ApplyHelioclastStoryPerks(cli.headless);
            }
            if (hAct.openInspector) {
                if (scoutPovActive_) ToggleScoutPov();
                showHelpModal_ = false;
                renderConfig_.inspectorOpen = true;
            }
            if (hAct.toggleAiOverlay) showAiOverlay_ = !showAiOverlay_;
            if (hAct.generateAiArena) {
                FlushProfileStats(false);
                ResetTransientSessionState();
                helioRecordedBosses_ = 0;
                helioRenderer_.ClearParticles();
                helioSim_.GenerateAIArena(aiArenaCounter_++, helioSim_.IsSandbox());
                helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
                ApplyHelioclastStoryPerks(cli.headless);
                audio_.TriggerChime(true);
            }
            if (hAct.pickRelicIdx >= 0) {
                if (helioSim_.PickRelic(hAct.pickRelicIdx)) audio_.TriggerChime(true);
            }
            if (hAct.returnToHub) {
                FlushProfileStats(true);
                ResetTransientSessionState();
                hangPreviewWasPrim_ = false;
                renderConfig_.inspectorOpen = false;
                renderConfig_.sunAzimuthDeg = 46.0f;
                renderConfig_.sunElevationDeg = 27.0f;
                helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
                helioRenderer_.ClearParticles();
                activeExp_ = ActiveExperience::Hub;
                arcadeHub_.SetHighlightedExperience(0);
            }
            if (uiAct.requestReloadShaders) shaders_.HotReloadModified(true);

            if (!cli.headless) {
                bool allowHelio = (!renderConfig_.inspectorOpen
                                   && helioSim_.Mode() == helioclast::HelioMode::Playing
                                   && !helioSim_.IsRelicDraftOpen()
                                   && !showHelpModal_
                                   && !cutsceneUi_.IsCutsceneOpen()
                                   && !inGameCine_.active
                                   && !inspector_.WantsMouse())
                               || (renderConfig_.inspectorOpen && uiAct.viewportHovered && !uiAct.gizmoOverOrUsing);
                ProcessHelioclastInput(rawDt, allowHelio);
            }

            while (nextCaptureIdx < cli.captureTicks.size() && timeStep_.TickCount() >= cli.captureTicks[nextCaptureIdx]) {
                uint64_t capTick = cli.captureTicks[nextCaptureIdx++];
                std::filesystem::path outPath = std::filesystem::path(cli.outDir) / ("tick_" + std::to_string(capTick) + ".png");
                bool ok = (renderConfig_.inspectorOpen || showGameHud_ || cutsceneUi_.IsCutsceneOpen() || inGameCine_.active)
                        ? harness::CaptureBackbufferToPng(fbW, fbH, outPath)
                        : harness::CaptureTextureRgba8ToPng(
                              helioRenderer_.LdrTextureId(), helioRenderer_.RenderWidth(), helioRenderer_.RenderHeight(), outPath);
                if (ok) {
                    capturedScreenshots.push_back(outPath.string());
                }
            }
            MaybeCaptureSequenceFrame(cli, fbW, fbH, (renderConfig_.inspectorOpen || showGameHud_ || cutsceneUi_.IsCutsceneOpen() || inGameCine_.active), capturedScreenshots);
            glContext_.SwapBuffers();
            if (cli.ticks > 0 && timeStep_.TickCount() >= cli.ticks) break;
            continue;
        }

        // Smooth Primordia camera fly-in, live 3D cinematic, Scout POV clamping & storm/visor atmosphere
        const float primCdt = cli.headless ? static_cast<float>(TimeStep::kFixedDt) : static_cast<float>(rawDt);
        StepCinematicAtmosphere(primCdt, cli.headless);
        if (inGameCine_.active && inGameCine_.kind == 1) {
            StepInGameCinematic(primCdt);
        } else {
            if (std::abs(scriptOrbitYaw_) > 1e-5f || std::abs(scriptOrbitPitch_) > 1e-5f || std::abs(scriptOrbitDist_) > 1e-5f) {
                camera_.Orbit(scriptOrbitYaw_, scriptOrbitPitch_);
                if (std::abs(scriptOrbitDist_) > 1e-5f) {
                    camera_.Zoom(scriptOrbitDist_);
                }
            }
            camera_.Update(primCdt);
            if (scoutPovActive_ && !renderConfig_.inspectorOpen) {
                glm::vec3 ct = camera_.Target();
                float gh = renderer_.Heightfield().SampleHeight(ct.x, ct.z);
                float minTgtY = std::max(gh, renderer_.Fluid().SeaLevel()) + 4.2f;
                if (ct.y < minTgtY) camera_.SetTargetY(minTgtY);
                // Also prevent actual camera eye Position() from clipping underground/underwater at negative Scout pitch!
                glm::vec3 eye = camera_.Position();
                float eyeGround = renderer_.Heightfield().SampleHeight(eye.x, eye.z);
                float minEyeY = std::max(eyeGround, renderer_.Fluid().SeaLevel()) + 2.2f;
                if (eye.y < minEyeY) {
                    camera_.SetTargetY(camera_.Target().y + (minEyeY - eye.y));
                }
            }
            if (!cli.headless && director_.Mode() == game::GameMode::MainMenu && !renderConfig_.inspectorOpen) {
                camera_.Orbit(static_cast<float>(rawDt * 5.5), 0.0f);
            }
        }

        if (!renderConfig_.inspectorOpen) {
            const float rScale = std::clamp(renderConfig_.renderScale, 0.50f, 1.0f);
            const int rw = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbW) * rScale)));
            const int rh = std::max(64, static_cast<int>(std::lround(static_cast<float>(fbH) * rScale)));
            renderer_.Resize(rw, rh);
            camera_.SetViewport(fbW, fbH);
        }

        profiler_.BeginFrame();

        // Advance GPU multi-element simulation + Breath of the World brush at exact fixed 1/60s ticks
        auto stepOneTick = [&](bool profileThis) {
            if (showHelpModal_ || cutsceneUi_.IsCutsceneOpen()) {
                return;
            }
            const float fixedDt = static_cast<float>(TimeStep::kFixedDt);
            for (float& cd : naturePodCooldowns_) {
                cd = std::max(0.0f, cd - fixedDt);
            }
            breath_.SyncGpuCursorProbe(renderer_.Fluid().LatestProbes().cursorSample, renderer_.Fluid().SeaLevel());
            rhi::BrushUBO brushUbo = breath_.StepTick(wantInhale_, wantExhale_, fixedDt);
            if (breath_.State().activeMode == 1) {
                director_.Tutorial().inhaledElement = true;
                const auto& pods = renderer_.Heightfield().stats.naturePods;
                if (naturePodCooldowns_.size() != pods.size()) {
                    naturePodCooldowns_.assign(pods.size(), 0.0f);
                }
                for (size_t i = 0; i < pods.size(); ++i) {
                    if (naturePodCooldowns_[i] > 0.0f) continue;
                    const auto& np = pods[i];
                    if (glm::length(breath_.State().cursorXZ - glm::vec2(np.pos.x, np.pos.z)) < 14.0f) {
                        if (np.kind == 0u) {
                            renderer_.Fluid().QueueWaterDrop(np.pos.x, np.pos.z, 12.0f, 3.2f);
                            director_.PushCallout(np.pos + glm::vec3(0.0f, 6.0f, 0.0f), "HYDRO POD BURST!", glm::vec3(0.35f, 0.85f, 1.0f), 2.0f);
                        } else {
                            renderer_.Fluid().QueueTotemPower(7, np.pos.x, np.pos.z, 16.0f);
                            director_.PushCallout(np.pos + glm::vec3(0.0f, 6.0f, 0.0f), "EMBER POD IGNITED!", glm::vec3(1.0f, 0.50f, 0.18f), 2.0f);
                        }
                        naturePodCooldowns_[i] = 12.0f;
                    }
                }
            }
            if (breath_.State().activeMode == 2) director_.Tutorial().exhaledElement = true;
            if (armedPowerSlot_ >= 0 && brushUbo.cursorPosRad.w < 0.5f) {
                const float armedRadii[5] = {36.0f, 44.0f, 24.0f, 20.0f, 24.0f};
                brushUbo.cursorPosRad.z = armedRadii[std::clamp(armedPowerSlot_, 0, 4)];
                brushUbo.matAmount.x = static_cast<float>(10 + armedPowerSlot_);
            }
            renderer_.Fluid().SetBrushCommand(brushUbo);

            if (!renderConfig_.closedBasinMode && !inGameCine_.active) {
                const auto& fm = renderer_.Fluid().Metrics();
                const bool metricsValid = renderer_.Fluid().HasValidReadback();
                auto dirOut = director_.StepTick(
                    fixedDt, renderConfig_, renderer_.Heightfield(),
                    renderer_.Fluid().LatestProbes(), fm.vegCells, true,
                    fm.obsidianCells, metricsValid);
                if (dirOut.triggerTsunami) {
                    renderer_.Fluid().TriggerTsunami(dirOut.tsunamiEdge, dirOut.tsunamiHeight, 145);
                }
                for (const auto& pw : dirOut.powers) {
                    renderer_.Fluid().QueueTotemPower(pw.powerId, pw.worldX, pw.worldZ, pw.radius);
                }
                if (dirOut.impactTrauma || dirOut.levelJustLost) {
                    camera_.AddTrauma(0.55f);
                    audio_.TriggerImpactBoom();
                }
                if (dirOut.totemJustAwakened || dirOut.levelJustWon) {
                    audio_.TriggerChime(dirOut.levelJustWon);
                    if (dirOut.levelJustWon) {
                        FlushProfileStats(true);
                    }
                }
                if (!cli.headless) {
                    // 6.0s pre-strike A.E.G.I.S. telegraph: clean voice + urgent Holo-Comm BEFORE impact (zero boom collision!)
                    if (dirOut.disasterTelegraphKind >= 0 && !visorActive_ && !cutsceneUi_.IsCutsceneOpen() && !inGameCine_.active) {
                        static constexpr const char* kEdges[4] = {"West", "East", "North", "South"};
                        std::string body;
                        std::string aegisWav;
                        const std::string& lvlId = director_.ActiveLevel().id;
                        if (dirOut.disasterTelegraphKind == 0) {
                            body = "Seismic pressure critical - magma eruption in 6s! Ready Ocean Water or [1] Petrify.";
                            if (!aegisFirstStrikeVoiced_ && lvlId == "L06") aegisWav = "vo_aegis_act2_lance.wav";
                            else if (!aegisFirstStrikeVoiced_ && lvlId == "L12") aegisWav = "vo_aegis_act3_purge.wav";
                            else aegisWav = "vo_aegis_eruption.wav";
                        } else if (dirOut.disasterTelegraphKind == 1) {
                            int eIdx = std::clamp(dirOut.disasterTelegraphEdge, 0, 3);
                            body = std::string("Orbital gravity pulse detected - ") + kEdges[eIdx] + " mega-tsunami in 6s! Ready [4] Cryo-Lock.";
                            aegisWav = (!aegisFirstStrikeVoiced_ && lvlId == "L12") ? "vo_aegis_act3_purge.wav" : "vo_aegis_tsunami.wav";
                        } else if (dirOut.disasterTelegraphKind == 2) {
                            body = "Orbital cinder flare locked - wildfire igniting in 6s! Ready [2] Rainstorm.";
                            aegisWav = "vo_aegis_wildfire.wav";
                        }
                        if (!body.empty()) {
                            story_.PushComm(story::Speaker::AEGIS, "A.E.G.I.S. // INCOMING: " + dirOut.disasterTelegraphLabel, body, 6.0f, true);
                        }
                        if (!aegisWav.empty() && aegisVoiceCooldown_ <= 0.0f) {
                            audio_.QueueVoiceWav(aegisWav);
                            aegisVoiceCooldown_ = 9.0f;
                            aegisFirstStrikeVoiced_ = true;
                        }
                    } else if (dirOut.disasterTriggeredKind >= 0) {
                        // On actual impact, avoid repeating an overlapping voice line — push concise alert if not already telegraphed
                        if (dirOut.disasterTriggeredKind == 3) {
                            story_.PushComm(story::Speaker::Pathfinder, "COLONY WEATHER // " + dirOut.disasterTriggeredLabel,
                                "Heavy atmospheric rainstorm sweeping across the archipelago.", 5.0f, false);
                        }
                    } else if (dirOut.totemJustAwakened) {
                        story_.PushComm(story::Speaker::Pathfinder, "PATHFINDER LEAD // TERRA-RELAY ONLINE",
                            "Relay synchronized! Colony shields holding steady - keep pushing, KAI-0!", 5.2f, false);
                    }
                    if (dirOut.levelJustWon && director_.ActiveLevel().id == "L12" && !story_.State().epilogueSeen) {
                        story_.State().epilogueSeen = true;
                        story_.State().Save();
                        BeginStoryCutscene(4, 0, false);
                    }
                }
                renderer_.UpdateAnimatedAgents(
                    director_.Villagers().PackedGpuAgents(),
                    director_.Villagers().DrawRanges(),
                    director_.Villagers().Totems());
            }

            if (director_.Mode() != game::GameMode::Paused) {
                renderer_.StepFluidTick(renderConfig_, shaders_, profileThis ? &profiler_ : nullptr);
            }
            if (recorder_.IsRecording() && (wantInhale_ || wantExhale_)) {
                const auto& bs = breath_.State();
                std::string line = (wantInhale_ ? "inhale " : "exhale ")
                    + std::to_string(bs.cursorXZ.x) + " " + std::to_string(bs.cursorXZ.y) + " 1";
                recorder_.RecordCommand(timeStep_.TickCount(), line);
            }
        };

        if (cli.headless) {
            timeStep_.StepDeterministicTick();
            stepOneTick(true);
        } else {
            timeStep_.BeginFrame(rawDt);
            int maxTicksThisFrame = 4;
            bool profiledSimThisFrame = false;
            bool tickedAny = false;
            while (maxTicksThisFrame-- > 0 && timeStep_.ConsumeTick()) {
                stepOneTick(!profiledSimThisFrame);
                profiledSimThisFrame = true;
                tickedAny = true;
            }
            timeStep_.ClampAccumulator();
            // Keep 3D cursor preview ring responsive while sim-paused!
            if (!tickedAny && timeStep_.IsPaused() && director_.Mode() == game::GameMode::Playing) {
                rhi::BrushUBO previewUbo = breath_.StepTick(false, false, 0.0f);
                if (armedPowerSlot_ >= 0) {
                    const float armedRadii[5] = {36.0f, 44.0f, 24.0f, 20.0f, 24.0f};
                    previewUbo.cursorPosRad.z = armedRadii[std::clamp(armedPowerSlot_, 0, 4)];
                    previewUbo.matAmount.x = static_cast<float>(10 + armedPowerSlot_);
                }
                renderer_.Fluid().SetBrushCommand(previewUbo);
            }
        }

        // Show 3D Spirit Orb + Ribbon + Vortex Funnel interactively in Play Mode, OR anchor KAI-0 heroically during KAI-0's 3D intro beat!
        bool isPlaying = (director_.Mode() == game::GameMode::Playing);
        bool kaiCineHero = inGameCine_.active && inGameCine_.kind == 1 && inGameCine_.speaker == story::Speaker::KAI0;
        bool showBreath = !renderConfig_.inspectorOpen && (!inGameCine_.active || kaiCineHero) && isPlaying && (!cli.headless || breath_.HasScriptedAction() || breath_.State().fill > 0.01f);
        breath_.UpdateRibbon(static_cast<float>(rawDt), static_cast<float>(timeStep_.SimTime()));
        if (kaiCineHero) {
            game::BreathState heroBs{};
            heroBs.carried = game::BreathMaterial::None;
            heroBs.fill = 0.0f;
            heroBs.radius = 0.0f;
            std::array<glm::vec3, 16> emptyRib{};
            glm::vec3 bobPos = inGameCine_.kaiHeroPos + glm::vec3(0.0f, std::sin(static_cast<float>(timeStep_.SimTime()) * 2.2f) * 1.1f, 0.0f);
            renderer_.SetBreathVisual(true, heroBs, bobPos, 2.4f, emptyRib);
        } else {
            renderer_.SetBreathVisual(
                showBreath,
                breath_.State(),
                breath_.OrbWorldPosition(static_cast<float>(timeStep_.SimTime())),
                breath_.OrbWorldRadius(),
                breath_.RibbonPoints());
        }

        renderer_.RenderFrame(camera_, renderConfig_, timeStep_.SimTime(), shaders_, profiler_);

        // Update live procedural miniaudio DSP parameters from GPU telemetry
        if (audio_.IsRunning()) {
            const bool primPausedSfx = timeStep_.IsPaused()
                || director_.Mode() != game::GameMode::Playing
                || showHelpModal_;
            const auto& fm = renderer_.Fluid().Metrics();
            audio::AudioTelemetry at;
            at.musicMode = 1;
            at.surfIntensity = primPausedSfx ? 0.35f : 1.0f;
            if (!primPausedSfx) {
                at.lavaIntensity    = std::clamp(static_cast<float>(fm.lavaVolumeM3 / 4000.0) + renderConfig_.eruptionRate * 0.06f, 0.0f, 1.0f);
                at.steamIntensity   = std::clamp(static_cast<float>(fm.reactEvents) / 25.0f, 0.0f, 1.0f);
                at.tsunamiIntensity = renderer_.Fluid().IsTsunamiActive() ? 0.95f : std::clamp(fm.maxSpeedMs / 14.0f, 0.0f, 0.45f);
                at.rainIntensity    = std::clamp(renderConfig_.rainRate * 2.5f, 0.0f, 1.0f);
                at.breathMode       = static_cast<float>(breath_.State().activeMode);
                at.breathMaterial   = static_cast<float>(static_cast<int>(breath_.State().carried));
                at.breathFill       = breath_.State().fill;
                bool ritualActive = false;
                for (const auto& t : director_.Villagers().Totems()) {
                    if (!t.awakened && t.ritualProgress > 0.01f) { ritualActive = true; break; }
                }
                at.shamanDrumIntensity = (ritualActive || director_.ShamanZealTimer() > 0.1f) ? 0.85f : 0.0f;
                at.combatIntensity = std::clamp(at.lavaIntensity * 0.7f + at.tsunamiIntensity + at.shamanDrumIntensity * 0.6f, 0.0f, 1.0f);
                if (inGameCine_.active) {
                    at.combatIntensity = std::max(at.combatIntensity, inGameCine_.isHostile ? 0.78f : 0.42f);
                    if (inGameCine_.isHostile) at.lavaIntensity = std::max(at.lavaIntensity, 0.65f);
                }
            }
            at.musicVolume = renderConfig_.musicVolume;
            at.masterVolume = renderConfig_.audioMuted ? 0.0f : renderConfig_.masterVolume;
            audio_.UpdateTelemetry(at);
        }

        if (pendingBlessing_ > 0) {
            pendingBlessing_ = 0;
            if (!inGameCine_.active) {
                if (timeStep_.IsPaused()) timeStep_.SetPaused(false);
                if (director_.TriggerTribalZealBlessing(renderer_.Heightfield())) {
                    audio_.TriggerChime(true);
                    camera_.AddTrauma(0.22f);
                }
            }
        }

        // Present scene + ImGui overlay (Inspector OR Player GameHUD/MainMenu)
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fbW, fbH);
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.06f, 0.07f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        if (!renderConfig_.inspectorOpen) {
            renderer_.BlitLdrToSwapchain(fbW, fbH);
        }

        inspector_.BeginFrame();
        auto uiActions = inspector_.Draw(
            renderer_, camera_, renderConfig_, timeStep_,
            glContext_, profiler_, shaders_, currentSeed_);
        game::HudViewState hudView{
            showGameHud_, showHelpModal_, showCampaignMap_, showQuickSettings_,
            zenPhotoMode_, tacticalMapView_, armedPowerSlot_, radialWheelOpen_, radialCenter_,
            showAiOverlay_, lastIslandFitness_.overallScore, lastIslandFitness_.styleName};
        game::HudActions hudActions{};
        const bool visorBlockingHud = visorActive_ && renderConfig_.visorOpen < 0.85f;
        bool primCineSkip = false;
        if (!cutsceneUi_.IsCutsceneOpen() && !inGameCine_.active && !visorBlockingHud) {
            hudActions = hud_.Draw(
                director_, breath_, renderer_, camera_, renderConfig_,
                timeStep_, profiler_, inspector_.Fonts(), hudView);
            lastHoveredRadialWedge_ = hudActions.hoveredRadialWedge;
        } else if (inGameCine_.active && !cutsceneUi_.IsCutsceneOpen() && (!visorActive_ || renderConfig_.visorOpen >= 0.90f)) {
            float cineProg = std::clamp(inGameCine_.elapsed / std::max(inGameCine_.duration, 0.1f), 0.0f, 1.0f);
            primCineSkip = cutsceneUi_.DrawInGameCinematicOverlay(
                cineProg, inGameCine_.beatElapsed, inGameCine_.activeBeat,
                static_cast<int>(inGameCine_.beats.size()), inGameCine_.speaker,
                inGameCine_.speakerTag.c_str(), inGameCine_.subtitle.c_str(),
                inGameCine_.isHostile, static_cast<float>(timeStep_.SimTime()), inspector_.Fonts(),
                BuildCutsceneAudioState());
        }
        if (!cutsceneUi_.IsCutsceneOpen() && renderConfig_.visorOpen < 0.995f) {
            cutsceneUi_.DrawVisorBootOverlay(renderConfig_.visorOpen, visorTheaterLabel_.c_str(),
                                             static_cast<float>(timeStep_.SimTime()), inspector_.Fonts());
        }
        bool primCommDismissed = false;
        if (!renderConfig_.inspectorOpen && !cutsceneUi_.IsCutsceneOpen() && !inGameCine_.active
            && !visorBlockingHud && !showHelpModal_ && !showCampaignMap_ && !showQuickSettings_
            && director_.Mode() == game::GameMode::Playing && showGameHud_ && !zenPhotoMode_) {
            cutsceneUi_.DrawHoloComms(story_.ActiveComm(), static_cast<float>(timeStep_.SimTime()),
                                      inspector_.Fonts(), 186.0f, primCommDismissed, audio_.VoiceLevel());
        }
        if (primCommDismissed) story_.DismissActiveComm();
        inspector_.EndFrame();
        if (primCineSkip) {
            EndInGameCinematic(true);
        }

        profiler_.EndFrame();

        // Dispatch Player HUD / Main Menu actions
        if (hudActions.requestToggleAiOverlay) {
            showAiOverlay_ = !showAiOverlay_;
        }
        if (hudActions.requestAiIslandStyle >= 0) {
            ResetTransientSessionState();
            StartAIIslandAndRebuild(static_cast<sim::IslandAIStyle>(std::clamp(hudActions.requestAiIslandStyle, 0, 2)));
            FocusCameraOnLevelStart();
            audio_.TriggerChime(true);
        }
        if (hudActions.requestStartLevel) {
            LaunchPrimordiaSector(hudActions.levelId, cli.headless, false);
            prevWallTime = glfwGetTime();
        }
        if (hudActions.requestStartSandbox) {
            ResetTransientSessionState();
            StartSandboxAndRebuild(hudActions.sandboxArchetype, currentSeed_);
            ApplyPrimordiaStoryPerks(cli.headless);
            FocusCameraOnLevelStart();
            prevWallTime = glfwGetTime();
        }
        if (hudActions.requestSandboxRegen) {
            ResetTransientSessionState();
            StartSandboxAndRebuild(director_.ActiveLevel().archetype, hudActions.sandboxNewSeed);
            ApplyPrimordiaStoryPerks(cli.headless);
            prevWallTime = glfwGetTime();
        }
        if (hudActions.requestToggleCampaignMap) {
            showCampaignMap_ = !showCampaignMap_;
        }
        if (hudActions.requestCameraJump) {
            float y = renderer_.Heightfield().SampleHeight(hudActions.cameraJumpXZ.x, hudActions.cameraJumpXZ.y);
            float tgtY = scoutPovActive_
                ? (std::max(y, renderer_.Fluid().SeaLevel()) + 4.2f)
                : std::max(y, 2.0f);
            camera_.FlyTo(
                glm::vec3(hudActions.cameraJumpXZ.x, tgtY, hudActions.cameraJumpXZ.y),
                camera_.Distance(), camera_.YawDeg(), camera_.PitchDeg(), 0.35f);
        }
        if (hudActions.requestSandboxTsunamiEdge >= 0) {
            renderer_.Fluid().TriggerTsunami(hudActions.requestSandboxTsunamiEdge, 11.5f, 140);
            camera_.AddTrauma(0.55f);
            audio_.TriggerImpactBoom();
        }
        if (hudActions.requestSandboxEruptToggle) {
            renderConfig_.eruptionRate = (renderConfig_.eruptionRate > 0.1f) ? 0.0f : 8.5f;
        }
        if (hudActions.requestSandboxMeteorCenter) {
            const auto& hf = renderer_.Heightfield();
            director_.TriggerTotemPower(4, hf.stats.basinSpot.x, hf.stats.basinSpot.z, renderConfig_);
        }
        if (hudActions.requestSandboxWildfire) {
            const auto& v = renderer_.Heightfield().stats.villageSpot;
            renderer_.Fluid().QueueTotemPower(7, v.x - 16.0f, v.z - 8.0f, 22.0f);
        }
        if (hudActions.requestSandboxReset) {
            ResetTransientSessionState();
            StartSandboxAndRebuild(director_.ActiveLevel().archetype, currentSeed_);
            ApplyPrimordiaStoryPerks(cli.headless);
            prevWallTime = glfwGetTime();
        }
        if (hudActions.requestRestartLevel) {
            ResetTransientSessionState();
            if (director_.IsSandbox()) {
                StartSandboxAndRebuild(director_.ActiveLevel().archetype, currentSeed_);
                ApplyPrimordiaStoryPerks(cli.headless);
            } else {
                LoadLevelAndRebuild(director_.ActiveLevel().id, false, 0);
                ApplyPrimordiaStoryPerks(cli.headless);
                director_.Tutorial().guidedActive = (!cli.headless && director_.ActiveLevel().id == "L01");
                director_.Tutorial().guidedStep = 0;
                renderConfig_.sunAzimuthDeg = director_.ActiveLevel().sunAzimuthStart;
                renderConfig_.sunElevationDeg = director_.ActiveLevel().sunElevationStart;
            }
            FocusCameraOnLevelStart();
            prevWallTime = glfwGetTime();
        }
        if (hudActions.requestNextLevel) {
            const auto& all = director_.AllLevels();
            if (!all.empty()) {
                size_t nextIdx = (director_.ActiveLevelIndex() + 1) % all.size();
                LaunchPrimordiaSector(all[nextIdx].id, cli.headless, false);
            }
            prevWallTime = glfwGetTime();
        }
        if (hudActions.requestShiftToAct2Helioclast) {
            FlushProfileStats(true);
            ResetTransientSessionState();
            story_.State().act2TwistSeen = true;
            if (!cli.headless) story_.State().Save();
            hangPreviewWasPrim_ = false;
            helioRecordedBosses_ = 0;
            helioSessionDirty_ = true;
            helioRenderer_.ClearParticles();
            helioSim_.Initialize(0, false);
            helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
            activeExp_ = ActiveExperience::Helioclast;
            // Play Act II Twist (Cutscene 1 + Act I Decision), then automatically chain Cutscene 2 -> HELIOCLAST Deploy!
            BeginStoryCutscene(1, 2, false);
            audio_.TriggerChime(true);
            prevWallTime = glfwGetTime();
        }
        if (hudActions.requestMainMenu) {
            ResetTransientSessionState();
            director_.ReturnToMenu();
        }
        if (hudActions.requestTogglePause) {
            director_.TogglePause();
            showQuickSettings_ = false;
            if (director_.Mode() == game::GameMode::Playing) {
                timeStep_.SetPaused(false);
            }
        }
        if (hudActions.requestToggleHelp) {
            showHelpModal_ = !showHelpModal_;
        }
        if (hudActions.requestDismissTutorial) {
            director_.Tutorial().dismissed = true;
        }
        if (hudActions.requestOpenInspector) {
            if (scoutPovActive_) ToggleScoutPov();
            showHelpModal_ = false;
            renderConfig_.inspectorOpen = true;
        }
        if (hudActions.requestQuit) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        if (hudActions.requestPowerSlot >= 0) {
            int slot = hudActions.requestPowerSlot;
            suppressMouseUntilRelease_ = true;
            if (director_.PowerCharges(slot) > 0) {
                if (slot == 3) {
                    // [4] Jellify Water is global -> trigger immediately
                    pendingPowerSlot_ = 3;
                    armedPowerSlot_ = -1;
                } else {
                    // Targeted powers arm the 3D cursor so player clicks where to cast on the island!
                    armedPowerSlot_ = (armedPowerSlot_ == slot) ? -1 : slot;
                }
            }
        }
        if (hudActions.requestToggleMapView) {
            ToggleTacticalMapView();
        }
        if (hudActions.requestFocusKind > 0) {
            if (scoutPovActive_) {
                scoutPovActive_ = false;
                renderConfig_.scoutPovActive = false;
                camera_.SetScoutMode(false);
            }
            suppressMouseUntilRelease_ = true;
            const auto& hf = renderer_.Heightfield();
            if (hudActions.requestFocusKind == 1) {
                camera_.FlyTo(hf.stats.calderaCenter, 195.0f, camera_.YawDeg(), 26.0f, 0.6f);
            } else if (hudActions.requestFocusKind == 2) {
                int edge = renderer_.Fluid().IsTsunamiActive() ? renderer_.Fluid().TsunamiEdge() : 3;
                if (!renderer_.Fluid().IsTsunamiActive()) {
                    if (const auto* nextEv = director_.NextUpcomingDisaster()) {
                        if (nextEv->kind == game::DisasterKind::Tsunami) edge = nextEv->edge;
                    }
                }
                glm::vec3 coast(0.0f, 8.0f, 160.0f);
                if (edge == 0) coast = glm::vec3(-160.0f, 8.0f, 0.0f);
                else if (edge == 1) coast = glm::vec3(160.0f, 8.0f, 0.0f);
                else if (edge == 2) coast = glm::vec3(0.0f, 8.0f, -160.0f);
                camera_.FlyTo(coast, 220.0f, camera_.YawDeg(), 24.0f, 0.6f);
            } else if (hudActions.requestFocusKind == 3) {
                camera_.FlyTo(hf.stats.villageSpot, 145.0f, camera_.YawDeg(), 25.0f, 0.6f);
            }
            tacticalMapView_ = false;
        }
        if (hudActions.requestElementFilter >= 0) {
            breath_.SetPickupFilter(static_cast<game::BreathMaterial>(hudActions.requestElementFilter));
        }
        if (hudActions.requestDemoPreset != 0) {
            pendingDemoPreset_ = hudActions.requestDemoPreset;
        }
        if (hudActions.requestToggleSimPause) {
            timeStep_.TogglePaused();
        }
        if (hudActions.requestTimeScale > 0.0f) {
            timeStep_.SetPaused(false);
            timeStep_.SetTimeScale(hudActions.requestTimeScale);
        }
        if (hudActions.requestTriggerZealBlessing) {
            pendingBlessing_ = 1;
        }
        if (hudActions.requestChannelPowerSlot >= 0) {
            if (director_.ChannelDevotionForPower(hudActions.requestChannelPowerSlot, renderer_.Heightfield())) {
                audio_.TriggerChime(false);
            }
        }
        if (hudActions.requestRallyTotemIdx >= 0) {
            director_.RallyShamansToTotem(hudActions.requestRallyTotemIdx);
            audio_.TriggerChime(false);
            suppressMouseUntilRelease_ = true;
        }
        if (hudActions.requestToggleZenMode) {
            zenPhotoMode_ = !zenPhotoMode_;
        }
        if (hudActions.requestToggleScoutPov) {
            ToggleScoutPov();
        }
        if (hudActions.requestToggleSettings) {
            showQuickSettings_ = !showQuickSettings_;
        }
        if (hudActions.requestToggleRadial) {
            radialWheelOpen_ = !radialWheelOpen_;
            radialToggleSticky_ = radialWheelOpen_;
            int winW = fbW, winH = fbH;
            glfwGetWindowSize(window, &winW, &winH);
            radialCenter_ = glm::vec2(static_cast<float>(winW) * 0.5f, static_cast<float>(winH) * 0.5f);
        }
        if (hudActions.requestCloseRadial) {
            radialWheelOpen_ = false;
            radialToggleSticky_ = false;
            suppressMouseUntilRelease_ = true;
        }
        if (std::abs(hudActions.requestBrushRadiusDelta) > 0.01f) {
            breath_.AdjustRadius(hudActions.requestBrushRadiusDelta);
        }
        if (hudActions.requestResetCamera) {
            ResetHeroCamera(false);
        }
        if (hudActions.requestReturnToHub || uiActions.requestReturnToHub) {
            FlushProfileStats(true);
            ResetTransientSessionState();
            hangPreviewWasPrim_ = false;
            renderConfig_.inspectorOpen = false;
            renderConfig_.sunAzimuthDeg = 46.0f;
            renderConfig_.sunElevationDeg = 27.0f;
            camera_.SetLookTarget(glm::vec3(0.0f, 14.0f, 0.0f), 225.0f, 22.0f, 22.0f);
            helioCamera_.SetLookTarget(glm::vec3(0.0f, 1.0f, 0.0f), 124.0f, 28.0f, 44.0f);
            activeExp_ = ActiveExperience::Hub;
            arcadeHub_.SetHighlightedExperience(1);
        }
        if (uiActions.requestExitInspector) {
            renderConfig_.inspectorOpen = false;
        }

        if (renderConfig_.inspectorOpen && uiActions.desiredViewportWidth >= 64 && uiActions.desiredViewportHeight >= 64) {
            renderer_.Resize(uiActions.desiredViewportWidth, uiActions.desiredViewportHeight);
            camera_.SetViewport(uiActions.desiredViewportWidth, uiActions.desiredViewportHeight);
        }
        if (uiActions.requestRegenerateIsland) {
            currentSeed_ = uiActions.newSeed;
            breath_.Reset();
            renderer_.RebuildIsland(currentSeed_, !renderConfig_.closedBasinMode, director_.ActiveLevel().archetype);
            director_.OnIslandRebuilt(renderer_.Heightfield(), renderConfig_);
            naturePodCooldowns_.assign(renderer_.Heightfield().stats.naturePods.size(), 0.0f);
            renderer_.UpdateAnimatedAgents(
                director_.Villagers().PackedGpuAgents(),
                director_.Villagers().DrawRanges(),
                director_.Villagers().Totems());
            prevWallTime = glfwGetTime();
        }
        if (uiActions.requestReloadShaders) {
            shaders_.HotReloadModified(true);
        }
        if (uiActions.requestResetHeroView) {
            ResetHeroCamera(false);
        }
        if (uiActions.requestResetWater) {
            renderer_.Fluid().ResetWater(!renderConfig_.closedBasinMode);
        }
        if (uiActions.requestTsunamiWest) {
            renderer_.Fluid().TriggerTsunami(0, 8.2f, 135);
        }
        if (uiActions.requestTsunamiSouth) {
            renderer_.Fluid().TriggerTsunami(3, 8.2f, 135);
        }
        if (uiActions.requestHighlandFlood) {
            const auto& sp = renderer_.Heightfield().stats.springSpot;
            renderer_.Fluid().QueueWaterDrop(sp.x, sp.z, 12.0f, 4.0f);
        }
        if (uiActions.requestLavaBurst) {
            const auto& br = renderer_.Heightfield().stats.breachSpot;
            renderer_.Fluid().QueueLavaDrop(br.x, br.z, 12.0f, 3.2f);
        }

        if (!cli.headless) {
            bool allowViewportControl = (!renderConfig_.inspectorOpen && !showHelpModal_ && !cutsceneUi_.IsCutsceneOpen() && !inGameCine_.active && director_.Mode() == game::GameMode::Playing && !inspector_.WantsMouse())
                                     || (renderConfig_.inspectorOpen && uiActions.viewportHovered && !uiActions.gizmoOverOrUsing);
            ProcessInteractiveInput(rawDt, allowViewportControl);
        }

        while (nextCaptureIdx < cli.captureTicks.size() && timeStep_.TickCount() >= cli.captureTicks[nextCaptureIdx]) {
            uint64_t capTick = cli.captureTicks[nextCaptureIdx++];
            std::filesystem::path outPath = std::filesystem::path(cli.outDir) / ("tick_" + std::to_string(capTick) + ".png");
            bool ok = false;
            if (renderConfig_.inspectorOpen || showGameHud_ || cutsceneUi_.IsCutsceneOpen() || inGameCine_.active || renderConfig_.visorOpen < 0.995f) {
                ok = harness::CaptureBackbufferToPng(fbW, fbH, outPath);
            } else {
                ok = harness::CaptureTextureRgba8ToPng(
                    renderer_.LdrTextureId(), renderer_.RenderWidth(), renderer_.RenderHeight(), outPath);
            }
            if (ok) {
                capturedScreenshots.push_back(outPath.string());
            }
        }
        MaybeCaptureSequenceFrame(cli, fbW, fbH,
            (renderConfig_.inspectorOpen || showGameHud_ || cutsceneUi_.IsCutsceneOpen() || inGameCine_.active || renderConfig_.visorOpen < 0.995f),
            capturedScreenshots);

        glContext_.SwapBuffers();

        if (cli.ticks > 0 && timeStep_.TickCount() >= cli.ticks) {
            break;
        }
    }

    uint32_t finalNanCount = 0;
    if (!cli.reportPath.empty()) {
        const auto finalFluid = renderer_.Fluid().FlushFinalMetrics(shaders_);
        finalNanCount = finalFluid.nanCellCount;

        harness::HarnessReport report;
        report.headless = cli.headless;
        report.seed = currentSeed_;
        report.ticksRun = timeStep_.TickCount();
        report.width = renderer_.RenderWidth();
        report.height = renderer_.RenderHeight();
        report.level = cli.level;
        report.gpuVendor = glContext_.Vendor();
        report.gpuRenderer = glContext_.Renderer();
        report.glVersion = glContext_.Version();
        report.glErrors = glContext_.ErrorCounts();
        report.totalGpuMs = profiler_.TotalGpuMs();
        report.passTimings = profiler_.Results();
        report.screenshots = capturedScreenshots;

        const auto& st = renderer_.Heightfield().stats;
        report.metrics["island"] = {
            {"min_height", st.minHeight},
            {"max_height", st.maxHeight},
            {"mean_height", st.meanHeight},
            {"edge_max_height", st.edgeMaxHeight},
            {"land_fraction", st.landFraction},
            {"village_slope_max", st.villageSlopeMax},
            {"totem_slope_max", st.totemSlopeMax},
            {"nan_count", st.nanCount},
            {"deterministic_hash", st.deterministicHash},
            {"caldera_radius", st.calderaRadius}
        };
        report.metrics["fluid"] = {
            {"total_volume_m3", finalFluid.totalVolumeM3},
            {"initial_volume_m3", finalFluid.initialVolumeM3},
            {"volume_drift_pct", finalFluid.volumeDriftPct},
            {"lava_volume_m3", finalFluid.lavaVolumeM3},
            {"obsidian_cells", finalFluid.obsidianCells},
            {"fire_cells", finalFluid.fireCells},
            {"veg_cells", finalFluid.vegCells},
            {"react_events", finalFluid.reactEvents},
            {"wet_cells", finalFluid.wetCellCount},
            {"nan_cells", finalFluid.nanCellCount},
            {"max_depth_m", finalFluid.maxDepthM},
            {"max_speed_ms", finalFluid.maxSpeedMs},
            {"sim_ticks", finalFluid.simTicks},
            {"closed_basin", renderConfig_.closedBasinMode}
        };
        const auto& obj = director_.Objectives();
        report.metrics["gameplay"] = {
            {"level_id", director_.ActiveLevel().id},
            {"level_name", director_.ActiveLevel().name},
            {"village_hp", obj.villageHp},
            {"totem_linked", obj.totemLinked},
            {"vegetation_pct", obj.vegetationPct},
            {"elapsed_sec", obj.elapsedSec},
            {"stars", obj.starsEarned},
            {"mode", static_cast<int>(director_.Mode())}
        };
        harness::WriteHarnessReport(report, cli.reportPath);
    }

    const auto finalErrors = glContext_.ErrorCounts();

    if (!cli.headless) {
        FlushProfileStats(true);
        story_.State().SyncFromConfig(renderConfig_);
        story_.State().Save();
    }
    ShutdownAll();

    if (finalErrors.high > 0 || finalErrors.medium > 0 || finalNanCount > 0) {
        Logger::Instance().Error("Exiting with non-zero code due to GL errors or fluid simulation NaNs.");
        return 2;
    }
    return 0;
}

} // namespace primordia
