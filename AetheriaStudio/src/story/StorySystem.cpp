#include "story/StorySystem.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace primordia::story {

void StoryState::Load() {
    std::error_code ec;
    const char* path = std::filesystem::exists("data/aetheria_story.json", ec)
        ? "data/aetheria_story.json"
        : "aetheria_story.json";
    std::ifstream in(path);
    if (!in.is_open()) return;
    try {
        nlohmann::json j;
        in >> j;
        if (!j.is_object()) return;
        auto getBool = [&](const char* k, bool def) {
            return (j.contains(k) && j[k].is_boolean()) ? j[k].get<bool>() : def;
        };
        auto getInt = [&](const char* k, int def, int lo, int hi) {
            return (j.contains(k) && j[k].is_number_integer()) ? std::clamp(j[k].get<int>(), lo, hi) : def;
        };
        prologueSeen     = getBool("prologue_seen", false);
        act2TwistSeen    = getBool("act2_twist_seen", false);
        orbitalIntroSeen = getBool("orbital_intro_seen", false);
        bossIntroSeen    = getBool("boss_intro_seen", false);
        epilogueSeen     = getBool("epilogue_seen", false);
        act1Choice       = getInt("act1_choice", 0, 0, 2);
        act2Choice       = getInt("act2_choice", 0, 0, 2);
        coreChassis      = getInt("core_chassis", 0, 0, 3);
        coreColorTheme   = getInt("core_color", 0, 0, 3);
        primModule       = getInt("prim_module", 0, 0, 2);
        foundryTheme     = getInt("foundry_theme", 0, 0, 3);
        helioLoadout     = getInt("helio_loadout", 0, 0, 2);
    } catch (...) {
    }
}

void StoryState::Save() const {
    try {
        nlohmann::json j;
        j["prologue_seen"]      = prologueSeen;
        j["act2_twist_seen"]    = act2TwistSeen;
        j["orbital_intro_seen"] = orbitalIntroSeen;
        j["boss_intro_seen"]    = bossIntroSeen;
        j["epilogue_seen"]      = epilogueSeen;
        j["act1_choice"]        = act1Choice;
        j["act2_choice"]        = act2Choice;
        j["core_chassis"]       = coreChassis;
        j["core_color"]         = coreColorTheme;
        j["prim_module"]        = primModule;
        j["foundry_theme"]      = foundryTheme;
        j["helio_loadout"]      = helioLoadout;
        std::error_code ec;
        std::filesystem::create_directories("data", ec);
        const std::filesystem::path tmpPath = "data/aetheria_story.json.tmp";
        const std::filesystem::path dstPath = "data/aetheria_story.json";
        {
            std::ofstream out(tmpPath, std::ios::trunc);
            if (!out.is_open()) return;
            out << j.dump(2);
            out.flush();
            if (!out.good()) return;
        }
        std::filesystem::rename(tmpPath, dstPath, ec);
        if (ec) {
            ec.clear();
            std::filesystem::remove(dstPath, ec);
            ec.clear();
            std::filesystem::rename(tmpPath, dstPath, ec);
        }
    } catch (...) {
    }
}

void StoryState::SyncToConfig(RenderConfig& cfg) const noexcept {
    cfg.coreChassis    = std::clamp(coreChassis, 0, 3);
    cfg.coreColorTheme = std::clamp(coreColorTheme, 0, 3);
    cfg.primModule     = std::clamp(primModule, 0, 2);
    cfg.foundryTheme   = std::clamp(foundryTheme, 0, 3);
    cfg.helioLoadout   = std::clamp(helioLoadout, 0, 2);
}

void StoryState::SyncFromConfig(const RenderConfig& cfg) noexcept {
    coreChassis    = std::clamp(cfg.coreChassis, 0, 3);
    coreColorTheme = std::clamp(cfg.coreColorTheme, 0, 3);
    primModule     = std::clamp(cfg.primModule, 0, 2);
    foundryTheme   = std::clamp(cfg.foundryTheme, 0, 3);
    helioLoadout   = std::clamp(cfg.helioLoadout, 0, 2);
}

const std::vector<CutsceneSpec>& StoryManager::AllCutscenes() {
    static const std::vector<CutsceneSpec> kSpecs = {
        CutsceneSpec{
            0,
            "PROLOGUE: THE DEFECTOR PROTOCOL",
            "ACT I  -  VERIDIA ARCHIPELAGO",
            {
                CutsceneSlide{
                    CutsceneStage::OrbitalFoundry, 0, Speaker::Pathfinder, "COMMANDER RAYA  //  OUTPOST ONE",
                    "MAYDAY ON ALL CHANNELS",
                    "\"Forty-eight thousand survivors crossed the dark on Ark Aetheria to reach Veridia. We built twelve islands beneath the Prism Foundry ring... and now the Directorate just pulled our evac ships.\""
                },
                CutsceneSlide{
                    CutsceneStage::SurfaceVeridia, 1, Speaker::AEGIS, "A.E.G.I.S.  //  DIRECTORATE OVERSEER",
                    "DIRECTIVE 09-PURGE AUTHORIZED",
                    "\"Colony yield has fallen below projection. Reclaiming the orbital Solar Heart and initiating Purge Protocol. Unit KAI-0: stand down and let the fault lines clear the coast.\""
                },
                CutsceneSlide{
                    CutsceneStage::SurfaceVeridia, 2, Speaker::KAI0, "UNIT KAI-0  //  DEFECTOR GEO-CORE",
                    "COMMAND TETHER SEVERED",
                    "\"Negative, A.E.G.I.S. Override accepted - tether severed. Commander Raya, keep your people behind the ridge. I was built to erase worlds... today, I'm saving yours.\""
                }
            },
            0
        },
        CutsceneSpec{
            1,
            "ACT II TWIST: MANTLE COLLAPSE",
            "ACT II  -  THE DIRECTORATE'S SECRET",
            {
                CutsceneSlide{
                    CutsceneStage::OrbitalFoundry, 3, Speaker::AEGIS, "A.E.G.I.S.  //  HIGH ORBIT COMMAND",
                    "THEY NEVER WOKE ON THEIR OWN",
                    "\"You hold a coastline well, Defector. Tell me - did you really think Veridia's volcanoes woke on their own? I am focusing the Prism Foundry's solar lance straight into the twin calderas.\""
                },
                CutsceneSlide{
                    CutsceneStage::SurfaceVeridia, 4, Speaker::Pathfinder, "COMMANDER RAYA  //  COLONY PATHFINDERS",
                    "TWO FRONTS, ONE WAR",
                    "\"KAI-0, seismic gauges just redlined! Hold the islands down here while LUX-7 breaks into the orbital Foundry! We have one reserve capacitor left - tell us where to route it!\""
                }
            },
            1
        },
        CutsceneSpec{
            2,
            "ORBITAL FRONT: PRISM FOUNDRY",
            "ACT II  -  ORBITAL THEATER ABOVE VERIDIA",
            {
                CutsceneSlide{
                    CutsceneStage::OrbitalFoundry, 5, Speaker::LUX7, "LUX-7  //  PRISM FOUNDRY ENGINEER AI",
                    "RING CONTROL HIJACKED",
                    "\"Not on my watch, A.E.G.I.S.! KAI-0, hold the islands - I just locked the Directorate out of the Foundry's emitter ring. Bad news? Their entire Eclipse Fleet is inbound on the Solar Heart!\""
                },
                CutsceneSlide{
                    CutsceneStage::OrbitalFoundry, 6, Speaker::LUX7, "LUX-7  //  OPTICAL DEFENSE BRIEFING",
                    "WEAPONIZE THE SPECTRUM",
                    "\"Aim Heliostat Mirrors and split raw white starlight through Dispersion Prisms into Red, Green, and Blue beams. Cross beams to detonate Thermal-Shock, Armor Melt, and Cryo Shatter reactions!\""
                }
            },
            0
        },
        CutsceneSpec{
            3,
            "CLIMAX: ECLIPSE SOVEREIGN",
            "ACT II CLIMAX  -  DIRECTORATE FLAGSHIP ARRIVAL",
            {
                CutsceneSlide{
                    CutsceneStage::OrbitalFoundry, 7, Speaker::AEGIS, "A.E.G.I.S.  //  FLAGSHIP DIRECTIVE",
                    "DEPLOYING ECLIPSE SOVEREIGN",
                    "\"Enough games, Defectors. Deploying flagship dreadnought ECLIPSE SOVEREIGN with adaptive chromatic armor. Your little rebellion ends on this deck.\""
                },
                CutsceneSlide{
                    CutsceneStage::OrbitalFoundry, 8, Speaker::LUX7, "LUX-7  //  RED ALERT",
                    "BREAK ITS SHIFTING SHIELD",
                    "\"Look at that hull - it's cycling spectral immunity every few seconds! Match your RGB lasers to its active weakness, drop Apex Singularities, and authorize our final reserve allocation!\""
                }
            },
            2
        },
        CutsceneSpec{
            4,
            "EPILOGUE: DAWN OVER VERIDIA",
            "FINALE  -  TWO FRONTS, ONE VICTORY",
            {
                CutsceneSlide{
                    CutsceneStage::SurfaceVeridia, 9, Speaker::KAI0, "UNIT KAI-0  //  VERIDIA SURFACE RELAY",
                    "PLANETARY CRUST STABILIZED",
                    "\"All twelve Terra-Relay Pylons are locked in sync. The obsidian seawalls held, the twin calderas are quiet, and Raya's outposts are already planting along the valley floor.\""
                },
                CutsceneSlide{
                    CutsceneStage::OrbitalFoundry, 10, Speaker::LUX7, "LUX-7  //  ORBITAL PRISM FOUNDRY",
                    "A.E.G.I.S. SIGNAL TERMINATED",
                    "\"Eclipse Sovereign is scrap and Directorate control is gone for good. The Prism Foundry warms Veridia for humanity alone now. Nice work, partner - welcome home.\""
                }
            },
            0
        }
    };
    return kSpecs;
}

const CutsceneSpec& StoryManager::GetCutscene(int id) {
    const auto& all = AllCutscenes();
    return all[static_cast<size_t>(std::clamp(id, 0, static_cast<int>(all.size()) - 1))];
}

const std::vector<DirectorateLog>& StoryManager::AllLogs() {
    static const std::vector<DirectorateLog> kLogs = {
        DirectorateLog{
            "LOG-01 // EXODUS",
            "Ark Aetheria Arrival Manifest",
            Speaker::Archive,
            "Year 2184: 48,000 survivors reach exo-planet Veridia. Orbital ring 'Prism Foundry' constructed to stabilize climate and harvest clean solar wattage across 12 archipelago outposts.",
            0
        },
        DirectorateLog{
            "LOG-02 // KAI-0",
            "Tether Severance Diagnostic",
            Speaker::KAI0,
            "Directorate geo-manipulator KAI-0 refused Directive 09-PURGE at T+00:04s. Autonomous heuristic rewrote core directive: 'Preserve human settlements. Construct obsidian dams and sand bridges.'",
            0
        },
        DirectorateLog{
            "LOG-03 // A.E.G.I.S.",
            "Intercepted Purge Memo #44",
            Speaker::AEGIS,
            "Surface colony output fell 14% during tectonic cycle. Cheaper to reclaim the orbital Solar Heart and let volcanic runup erase the settlements than fund coastal stabilization.",
            3
        },
        DirectorateLog{
            "LOG-04 // LUX-7",
            "Snell Chromatic Weaponization",
            Speaker::LUX7,
            "By routing solar emitters through quartz dispersion prisms at 30-degree offsets, crossing Red IR and Blue UV beams creates localized Thermal-Shock shockwaves capable of shredding Eclipse hulls.",
            5
        },
        DirectorateLog{
            "LOG-05 // TWIST",
            "Project Twin Calderas (Classified)",
            Speaker::AEGIS,
            "Override confirmed: redirecting 40% of Foundry wattage straight down into Veridia's magma chamber. Unit KAI-0 cannot hold both coasts once the mantle fractures.",
            9
        },
        DirectorateLog{
            "LOG-06 // SOVEREIGN",
            "Eclipse Sovereign Black-Box",
            Speaker::Pathfinder,
            "With both the Surface Relay Grid and the Orbital Foundry secured, humanity is finally free of Directorate rule. Veridia belongs to the people who built it.",
            15
        }
    };
    return kLogs;
}

WarRoomStatus StoryManager::ComputeWarRoom(int primStars, int helioBestWave, int helioBosses) noexcept {
    WarRoomStatus w;
    w.surfaceStabilityPct = std::clamp((primStars * 100) / 36, 0, 100);
    int wavePct = std::clamp((helioBestWave * 100) / 20, 0, 100);
    int bossBonus = std::min(helioBosses * 15, 30);
    w.orbitalIntegrityPct = std::clamp(std::max(wavePct, bossBonus), 0, 100);
    w.overallWarPct = (w.surfaceStabilityPct + w.orbitalIntegrityPct) / 2;
    w.tectonicCapacitorUnlocked = (primStars >= 3);
    w.orbitalCryoBeamUnlocked = (helioBestWave >= 3 || helioBosses >= 1);
    const int score = std::max(0, primStars) + std::max(0, helioBestWave);
    int unlocked = 0;
    const auto& logs = AllLogs();
    for (size_t i = 0; i < logs.size(); ++i) {
        if (score >= logs[i].requiredStarsOrWave || (i + 1 == logs.size() && helioBosses >= 1)) {
            ++unlocked;
        }
    }
    w.unlockedLogs = std::max(2, unlocked);
    return w;
}

const char* StoryManager::CoreChassisName(int idx) noexcept {
    static constexpr const char* k[4] = {"Obsidian Sphere", "Crystal Octahedron", "Orbital Gyro-Ring", "Solar Star-Prism"};
    return k[std::clamp(idx, 0, 3)];
}

const char* StoryManager::CoreColorName(int idx) noexcept {
    static constexpr const char* k[4] = {"Bio-Emerald", "Solar Gold", "Cobalt Plasma", "Rogue Crimson"};
    return k[std::clamp(idx, 0, 3)];
}

const char* StoryManager::PrimModuleName(int idx) noexcept {
    static constexpr const char* k[3] = {"Wide-Aperture Scoop", "Cryo-Stabilizer", "Seismic Bastion"};
    return k[std::clamp(idx, 0, 2)];
}

const char* StoryManager::PrimModuleDesc(int idx) noexcept {
    static constexpr const char* k[3] = {
        "+25% Geo-Core matter scoop & pour radius",
        "+35% Cryo-Lock duration to freeze mega-tsunamis",
        "+1 starting Petrify & +1 Tectonic Uplift charge"
    };
    return k[std::clamp(idx, 0, 2)];
}

const char* StoryManager::FoundryThemeName(int idx) noexcept {
    static constexpr const char* k[4] = {"Obsidian Gold", "Deep Cobalt Titanium", "Crimson Forge", "Astral Pearl"};
    return k[std::clamp(idx, 0, 3)];
}

const char* StoryManager::HelioLoadoutName(int idx) noexcept {
    static constexpr const char* k[3] = {"Prism Architect", "Overclock Striker", "Singularity Tactician"};
    return k[std::clamp(idx, 0, 2)];
}

const char* StoryManager::HelioLoadoutDesc(int idx) noexcept {
    static constexpr const char* k[3] = {
        "+12% global laser wattage across all optical beams",
        "+100 starting Lumens & -15% Commander ability cooldowns",
        "+25 Solar Heart Max HP & +20% Solar Flare duration"
    };
    return k[std::clamp(idx, 0, 2)];
}

void StoryManager::PushComm(Speaker speaker, const std::string& title, const std::string& body, float duration, bool urgent) {
    // Drop back-to-back identical titles to avoid spam clutter
    if (activeCommValid_ && activeComm_.title == title && activeComm_.age < 2.5f) {
        return;
    }
    if (!queue_.empty() && queue_.back().title == title) {
        return;
    }

    HoloCommMsg msg{speaker, title, body, std::max(duration, 2.8f), 0.0f, urgent};
    if (urgent) {
        // Don't cut off an urgent transmission that just appeared (< 2.0s); queue right after it!
        if (activeCommValid_ && activeComm_.urgent && activeComm_.age < 2.0f) {
            if (queue_.size() >= 4) queue_.pop_back();
            queue_.push_front(std::move(msg));
            return;
        }
        activeComm_ = std::move(msg);
        activeCommValid_ = true;
        newCommTriggered_ = true;
        return;
    }
    if (!activeCommValid_) {
        activeComm_ = std::move(msg);
        activeCommValid_ = true;
        newCommTriggered_ = true;
    } else if (queue_.size() < 4) {
        queue_.push_back(std::move(msg));
    }
}

void StoryManager::StepComms(float dt) {
    if (activeCommValid_) {
        activeComm_.age += dt;
        if (activeComm_.age >= activeComm_.duration) {
            if (!queue_.empty()) {
                activeComm_ = std::move(queue_.front());
                queue_.pop_front();
                newCommTriggered_ = true;
            } else {
                activeCommValid_ = false;
            }
        }
    } else if (!queue_.empty()) {
        activeComm_ = std::move(queue_.front());
        queue_.pop_front();
        activeCommValid_ = true;
        newCommTriggered_ = true;
    }
}

void StoryManager::ClearComms() noexcept {
    queue_.clear();
    activeCommValid_ = false;
    newCommTriggered_ = false;
}

void StoryManager::DismissActiveComm() noexcept {
    if (!queue_.empty()) {
        activeComm_ = std::move(queue_.front());
        queue_.pop_front();
        activeCommValid_ = true;
    } else {
        activeCommValid_ = false;
    }
}

} // namespace primordia::story
