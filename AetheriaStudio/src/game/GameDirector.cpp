#include "game/GameDirector.hpp"

#include "core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace primordia::game {

void GameDirector::Initialize(bool startInMenu, bool persistProgress) {
    persistProgress_ = persistProgress;
    levels_ = LevelLoader::LoadAllLevels();
    bestStars_.assign(levels_.size(), 0);
    if (persistProgress_) {
        LoadProgress();
    }
    activeLevelIdx_ = 0;
    activeLevel_ = levels_.front();
    mode_ = startInMenu ? GameMode::MainMenu : GameMode::Playing;
    Logger::Instance().Info("GameDirector loaded " + std::to_string(levels_.size()) + " curated archipelago levels");
}

void GameDirector::SaveProgress() const {
    if (!persistProgress_) return;
    try {
        nlohmann::json j;
        j["schema_version"] = 1;
        for (size_t i = 0; i < levels_.size() && i < bestStars_.size(); ++i) {
            j["stars"][levels_[i].id] = bestStars_[i];
        }
        std::error_code ec;
        std::filesystem::create_directories("data", ec);
        const std::filesystem::path tmpPath = "data/save_progress.json.tmp";
        const std::filesystem::path dstPath = "data/save_progress.json";
        {
            std::ofstream ofs(tmpPath, std::ios::out | std::ios::trunc);
            if (!ofs.is_open()) return;
            ofs << j.dump(2);
        }
        std::filesystem::rename(tmpPath, dstPath, ec);
        if (ec) {
            std::filesystem::copy_file(tmpPath, dstPath, std::filesystem::copy_options::overwrite_existing, ec);
            std::filesystem::remove(tmpPath, ec);
        }
        // Keep legacy root copy synced if one exists
        if (std::filesystem::exists("save_progress.json", ec)) {
            std::ofstream leg("save_progress.json", std::ios::out | std::ios::trunc);
            if (leg.is_open()) leg << j.dump(2);
        }
    } catch (...) {}
}

void GameDirector::LoadProgress() {
    std::error_code ec;
    const char* path = std::filesystem::exists("data/save_progress.json", ec)
        ? "data/save_progress.json"
        : "save_progress.json";
    std::ifstream ifs(path);
    if (!ifs.is_open()) return;
    try {
        nlohmann::json j = nlohmann::json::parse(ifs);
        if (j.contains("stars") && j["stars"].is_object()) {
            for (size_t i = 0; i < levels_.size() && i < bestStars_.size(); ++i) {
                if (j["stars"].contains(levels_[i].id) && j["stars"][levels_[i].id].is_number_integer()) {
                    bestStars_[i] = std::clamp(j["stars"][levels_[i].id].get<int>(), 0, 3);
                }
            }
        }
    } catch (const std::exception& ex) {
        Logger::Instance().Warn(std::string("GameDirector::LoadProgress fallback: ") + ex.what());
    }
}

void GameDirector::StartLevel(const std::string& levelId, RenderConfig& renderCfg) {
    for (size_t i = 0; i < levels_.size(); ++i) {
        if (levels_[i].id == levelId) {
            StartLevelByIndex(i, renderCfg);
            return;
        }
    }
    StartLevelByIndex(0, renderCfg);
}

void GameDirector::StartLevelByIndex(size_t idx, RenderConfig& renderCfg) {
    if (levels_.empty()) return;
    sandboxMode_ = false;
    activeLevelIdx_ = std::min(idx, levels_.size() - 1);
    activeLevel_ = levels_[activeLevelIdx_];
    for (auto& d : activeLevel_.disasters) {
        d.telegraphed = false;
        d.triggered = false;
    }

    obj_ = ObjectiveStatus{};
    obj_.durationSec = activeLevel_.durationSec;
    powerCharges_ = {
        activeLevel_.powers.petrify,
        activeLevel_.powers.rain,
        activeLevel_.powers.uplift,
        activeLevel_.powers.still,
        activeLevel_.powers.meteor
    };
    queuedPowers_.clear();
    safePathXZ_.clear();
    eruptionTimer_ = 0.0f;
    activeEruptionRate_ = 0.0f;
    rainTimer_ = 0.0f;
    totemBonusAwarded_ = false;
    initialLinkChecked_ = false;
    engineeringFeats_ = 0;
    baselineObsidianCells_ = 0;
    baselineObsidianCaptured_ = false;
    lastObsidianMilestone_ = 0;
    devotion_ = 35.0f;
    kaiAlertCooldown_ = 0.0f;
    bridgeFeatAwarded_.clear();
    tutorial_ = TutorialProgress{};
    callouts_.clear();
    whispers_.clear();

    renderCfg.sunAzimuthDeg   = activeLevel_.sunAzimuthStart;
    renderCfg.sunElevationDeg = activeLevel_.sunElevationStart;
    renderCfg.eruptionRate    = 0.0f;
    renderCfg.rainRate        = 0.0f;
    renderCfg.stillWaterTimer = 0.0f;
    renderCfg.springEnabled   = (activeLevel_.archetype == sim::IslandArchetype::VolcanicCove
                              || activeLevel_.archetype == sim::IslandArchetype::CanyonWaterfalls
                              || activeLevel_.archetype == sim::IslandArchetype::TwinCalderas);
    renderCfg.springRate      = (activeLevel_.archetype == sim::IslandArchetype::CanyonWaterfalls) ? 13.5f : 9.5f;
    renderCfg.closedBasinMode = false;

    bannerMsg_ = activeLevel_.id + ": " + activeLevel_.name + " - " + activeLevel_.subtitle;
    bannerTimer_ = 5.5f;
    PushWhisper(activeLevel_.name + " - " + activeLevel_.subtitle, 0, 5.0f);
    if (!activeLevel_.tip.empty()) {
        kaiMessage_ = activeLevel_.tip;
        kaiMood_ = 1;
        ++kaiRevision_;
    }
    mode_ = GameMode::Playing;
}

void GameDirector::StartSandbox(sim::IslandArchetype archetype, uint64_t seed, RenderConfig& renderCfg) {
    sandboxMode_ = true;
    activeLevel_ = LevelSpec{};
    activeLevel_.id = "SANDBOX";
    activeLevel_.name = std::string("Creative Sandbox - ") + sim::ArchetypeName(archetype);
    activeLevel_.subtitle = "Infinite Powers. Sculpt islands, summon eruptions, tsunamis & meteors at will!";
    activeLevel_.archetype = archetype;
    activeLevel_.seed = seed;
    activeLevel_.durationSec = 9999.0f;
    activeLevel_.disasters.clear();

    obj_ = ObjectiveStatus{};
    obj_.durationSec = 9999.0f;
    powerCharges_ = {99, 99, 99, 99, 99};
    queuedPowers_.clear();
    safePathXZ_.clear();
    eruptionTimer_ = 0.0f;
    activeEruptionRate_ = 0.0f;
    rainTimer_ = 0.0f;
    totemBonusAwarded_ = false;
    initialLinkChecked_ = false;
    engineeringFeats_ = 0;
    baselineObsidianCells_ = 0;
    baselineObsidianCaptured_ = false;
    lastObsidianMilestone_ = 0;
    devotion_ = 100.0f;
    kaiAlertCooldown_ = 0.0f;
    bridgeFeatAwarded_.clear();
    tutorial_ = TutorialProgress{};
    callouts_.clear();
    whispers_.clear();

    renderCfg.sunAzimuthDeg   = 46.0f;
    renderCfg.sunElevationDeg = 27.0f;
    renderCfg.eruptionRate    = 0.0f;
    renderCfg.rainRate        = 0.0f;
    renderCfg.stillWaterTimer = 0.0f;
    renderCfg.springEnabled   = (archetype == sim::IslandArchetype::VolcanicCove
                              || archetype == sim::IslandArchetype::CanyonWaterfalls
                              || archetype == sim::IslandArchetype::TwinCalderas);
    renderCfg.springRate      = (archetype == sim::IslandArchetype::CanyonWaterfalls) ? 13.5f : 9.5f;
    renderCfg.closedBasinMode = false;

    bannerMsg_ = "CREATIVE SANDBOX: " + std::string(sim::ArchetypeName(archetype)) + " - Unlimited Geo-Core Tech!";
    kaiMessage_ = "Sandbox Online! Test 'AI Generate Island' or press [B] for Colony AI Telemetry & [F2] for Scout POV!";
    kaiMood_ = 0;
    ++kaiRevision_;
    bannerTimer_ = 4.5f;
    mode_ = GameMode::Playing;
}

void GameDirector::OnIslandRebuilt(const sim::IslandHeightfield& hf, RenderConfig& renderCfg) {
    villagers_.InitializeFromIsland(hf);
    size_t vCount = std::max<size_t>(hf.stats.villages.size(), 1);
    villageHps_.assign(vCount, 100.0f);
    villageSafes_.assign(vCount, true);
    bridgeFeatAwarded_.assign(villagers_.Totems().size(), false);
    safePathXZ_.clear();
    queuedPowers_.clear();
    eruptionTimer_ = 0.0f;
    activeEruptionRate_ = 0.0f;
    rainTimer_ = 0.0f;
    totemBonusAwarded_ = false;
    initialLinkChecked_ = false;
    engineeringFeats_ = 0;
    baselineObsidianCells_ = 0;
    baselineObsidianCaptured_ = false;
    lastObsidianMilestone_ = 0;
    devotion_ = sandboxMode_ ? 100.0f : 35.0f;
    kaiAlertCooldown_ = 0.0f;
    callouts_.clear();
    renderCfg.eruptionRate = 0.0f;
    renderCfg.rainRate = 0.0f;
    renderCfg.stillWaterTimer = 0.0f;
    renderCfg.springEnabled = hf.stats.hasSpringShrine;
    if (hf.stats.hasSpringShrine) {
        renderCfg.springRate = (hf.params.archetype == sim::IslandArchetype::CanyonWaterfalls) ? 13.5f : 9.5f;
    }
}

int GameDirector::TotalEarnedStars() const noexcept {
    int sum = 0;
    for (int s : bestStars_) sum += s;
    return sum;
}

void GameDirector::RestartCurrentLevel(RenderConfig& renderCfg) {
    if (sandboxMode_) {
        StartSandbox(activeLevel_.archetype, activeLevel_.seed, renderCfg);
    } else {
        StartLevelByIndex(activeLevelIdx_, renderCfg);
    }
}

void GameDirector::TogglePause() noexcept {
    if (mode_ == GameMode::Playing) mode_ = GameMode::Paused;
    else if (mode_ == GameMode::Paused) mode_ = GameMode::Playing;
}

bool GameDirector::TriggerTotemPower(int slot, float worldX, float worldZ, RenderConfig& renderCfg) {
    if (mode_ != GameMode::Playing) return false;
    if (slot < 0 || slot >= 5) return false;
    if (slot == 3 && !sandboxMode_ && renderCfg.stillWaterTimer > 8.0f) {
        PushWhisper("Cryo-Lock is already active! Wait before re-casting.", 2, 2.8f);
        return false;
    }
    if (!sandboxMode_ && powerCharges_[slot] <= 0) {
        return false;
    }
    if (!sandboxMode_) {
        --powerCharges_[slot];
    }

    PendingPowerDispatch p;
    p.worldX = worldX;
    p.worldZ = worldZ;
    if (slot == 0) {
        p.powerId = 3; // Petrify
        p.radius = 36.0f;
        bannerMsg_ = "PETRIFY CAST: Molten lava frozen into solid Obsidian!";
    } else if (slot == 1) {
        p.powerId = 4; // Rainstorm
        p.radius = 44.0f;
        rainTimer_ = std::max(rainTimer_, 6.0f);
        renderCfg.rainRate = 0.25f;
        bannerMsg_ = "RAINSTORM CAST: Wildfires quenched & valley bloomed!";
    } else if (slot == 2) {
        p.powerId = 5; // Uplift
        p.radius = 24.0f;
        bannerMsg_ = "UPLIFT CAST: Permanent volcanic seawall raised!";
    } else if (slot == 3) {
        p.powerId = 6; // Cryo-Lock
        p.radius = 768.0f;
        float dur = 12.0f * jellifyDurationScale_;
        renderCfg.stillWaterTimer = std::min(dur * 1.5f, renderCfg.stillWaterTimer + dur);
        bannerMsg_ = "CRYO-LOCK ENGAGED: Ocean & tsunamis frozen solid!";
    } else {
        p.powerId = 8; // Volcanic Meteor / Dam-Breaker
        p.radius = 24.0f;
        bannerMsg_ = "METEOR BLAST: Dam shattered & crater carved!";
    }
    bannerTimer_ = 3.5f;
    tutorial_.castPower = true;
    queuedPowers_.push_back(p);
    Logger::Instance().Info(bannerMsg_);
    return true;
}

const DisasterEvent* GameDirector::NextUpcomingDisaster() const noexcept {
    for (const auto& d : activeLevel_.disasters) {
        if (!d.triggered) return &d;
    }
    return nullptr;
}

void GameDirector::PushCallout(const glm::vec3& pos, const std::string& text, const glm::vec3& col, float life) {
    if (callouts_.size() >= 12) {
        callouts_.erase(callouts_.begin());
    }
    callouts_.push_back(WorldCallout{pos, text, col, 0.0f, life});
}

void GameDirector::PushWhisper(const std::string& text, int kind, float life) {
    if (whispers_.size() >= 4) {
        whispers_.erase(whispers_.begin());
    }
    whispers_.push_back(OracleWhisper{text, kind, 0.0f, life});
}

bool GameDirector::TriggerTribalZealBlessing(const sim::IslandHeightfield& hf) {
    if (mode_ != GameMode::Playing) return false;
    if (villagers_.ZealTimer() > 7.5f) {
        PushWhisper("Colony Overdrive is already active!", 3, 2.5f);
        return false;
    }
    if (!sandboxMode_ && devotion_ < 40.0f) return false;
    if (!sandboxMode_) devotion_ = std::max(0.0f, devotion_ - 40.0f);

    for (size_t vi = 0; vi < villageHps_.size(); ++vi) {
        if (villageHps_[vi] > 0.01f) {
            villageHps_[vi] = std::min(100.0f, villageHps_[vi] + 22.0f);
            if (vi < hf.stats.villages.size()) {
                PushCallout(hf.stats.villages[vi].center + glm::vec3(0.0f, 12.0f, 0.0f),
                            "OVERDRIVE! +22% HP", glm::vec3(0.35f, 0.96f, 0.58f), 2.8f);
            }
        }
    }
    villagers_.TriggerZealSurge(12.0f);
    PushWhisper("Colony Overdrive active: Outposts repaired (+22% HP) & Pathfinders boosted (+55% speed)!", 3, 5.0f);
    return true;
}

bool GameDirector::ChannelDevotionForPower(int slot, const sim::IslandHeightfield& hf) {
    if (mode_ != GameMode::Playing) return false;
    if (slot < 0 || slot >= 5) return false;
    if (!sandboxMode_ && devotion_ < 50.0f) return false;
    if (!sandboxMode_) devotion_ = std::max(0.0f, devotion_ - 50.0f);

    ++powerCharges_[slot];
    const char* pNames[5] = {"Petrify", "Rainstorm", "Uplift", "Cryo-Lock", "Meteor"};
    std::string msg = std::string("+1 ") + pNames[slot] + " Charge";
    PushCallout(hf.stats.villageSpot + glm::vec3(0.0f, 14.0f, 0.0f), msg, glm::vec3(1.0f, 0.84f, 0.32f), 2.6f);
    PushWhisper("Resonance routed into " + std::string(pNames[slot]) + " (+1 Charge)!", 0, 4.5f);
    return true;
}

void GameDirector::RallyShamansToTotem(int totemIdx) {
    const auto& tots = villagers_.Totems();
    if (totemIdx < 0 || totemIdx >= static_cast<int>(tots.size())) return;
    if (tots[totemIdx].awakened) return;
    villagers_.SetPriorityTotem(totemIdx);
    PushCallout(tots[totemIdx].pos + glm::vec3(0.0f, 13.0f, 0.0f),
                "PATHFINDERS RALLIED!", glm::vec3(1.0f, 0.82f, 0.30f), 2.4f);
    PushWhisper("Colony Pathfinders rallied toward " + tots[totemIdx].name + "!", 0, 4.2f);
}

DirectorTickOutput GameDirector::StepTick(
    float dt,
    RenderConfig& renderCfg,
    const sim::IslandHeightfield& hf,
    const rhi::SimProbesGPU& probes,
    uint32_t vegCells,
    bool allowWinLose,
    uint32_t obsidianCells,
    bool metricsValid) {
    DirectorTickOutput out;

    if (mode_ == GameMode::Paused) {
        return out;
    }

    if (bannerTimer_ > 0.0f) {
        bannerTimer_ = std::max(0.0f, bannerTimer_ - dt);
    }

    for (auto it = callouts_.begin(); it != callouts_.end();) {
        it->age += dt;
        if (it->age >= it->lifetime) it = callouts_.erase(it);
        else ++it;
    }
    for (auto it = whispers_.begin(); it != whispers_.end();) {
        it->age += dt;
        if (it->age >= it->lifetime) it = whispers_.erase(it);
        else ++it;
    }

    // Keep wildlife, canoes & villagers softly animated on Main Menu backdrop!
    if (mode_ == GameMode::MainMenu) {
        villagers_.StepTick(dt, hf, probes.walkMaskBits, villageHps_, villageSafes_);
        return out;
    }

    if (mode_ != GameMode::Playing) {
        return out;
    }

    if (!queuedPowers_.empty()) {
        for (const auto& pw : queuedPowers_) {
            if (pw.powerId == 8) out.impactTrauma = true;
            const char* castLbl = nullptr;
            glm::vec3 castCol(0.45f, 0.90f, 1.0f);
            if (pw.powerId == 3) { castLbl = "PETRIFIED!"; castCol = {0.45f, 0.72f, 1.0f}; }
            else if (pw.powerId == 4) { castLbl = "RAINSTORM!"; castCol = {0.32f, 0.92f, 0.65f}; }
            else if (pw.powerId == 5) { castLbl = "SEAWALL RAISED!"; castCol = {1.0f, 0.78f, 0.28f}; }
            else if (pw.powerId == 6) { castLbl = "TIDE FROZEN!"; castCol = {0.25f, 0.92f, 0.88f}; }
            else if (pw.powerId == 8) { castLbl = "METEOR IMPACT!"; castCol = {1.0f, 0.38f, 0.20f}; }
            if (castLbl) {
                float cy = hf.SampleHeight(pw.worldX, pw.worldZ);
                PushCallout(glm::vec3(pw.worldX, cy + 8.0f, pw.worldZ), castLbl, castCol, 2.2f);
            }
        }
        out.powers = std::move(queuedPowers_);
        queuedPowers_.clear();
        out.powerJustActivated = true;
    }

    // Guided Awakening on L01 pauses disasters during Steps 0..2 so new players learn stress-free!
    bool pauseTimeline = (activeLevel_.id == "L01" && !sandboxMode_ && tutorial_.guidedActive && !tutorial_.dismissed && tutorial_.guidedStep < 3);
    if (!pauseTimeline) {
        obj_.elapsedSec += dt;
    }
    float prog = std::clamp(obj_.elapsedSec / std::max(activeLevel_.durationSec, 1.0f), 0.0f, 1.0f);
    // Smooth dramatic sun arc across the level duration
    if (!sandboxMode_ && std::abs(activeLevel_.sunElevationEnd - activeLevel_.sunElevationStart) > 0.5f) {
        renderCfg.sunElevationDeg = activeLevel_.sunElevationStart
            + (activeLevel_.sunElevationEnd - activeLevel_.sunElevationStart) * prog;
    }

    // Active disaster timers
    if (eruptionTimer_ > 0.0f) {
        eruptionTimer_ = std::max(0.0f, eruptionTimer_ - dt);
        renderCfg.eruptionRate = (eruptionTimer_ > 0.0f) ? activeEruptionRate_ : 0.0f;
    }
    if (rainTimer_ > 0.0f) {
        rainTimer_ = std::max(0.0f, rainTimer_ - dt);
        renderCfg.rainRate = (rainTimer_ > 0.0f) ? 0.25f : 0.0f;
    }
    if (renderCfg.stillWaterTimer > 0.0f) {
        renderCfg.stillWaterTimer = std::max(0.0f, renderCfg.stillWaterTimer - dt);
    }

    // Telegraph upcoming A.E.G.I.S. strikes 6.0s BEFORE impact (breathing room + clean voice telegraph!)
    for (auto& d : activeLevel_.disasters) {
        if (!d.telegraphed && !d.triggered && obj_.elapsedSec >= std::max(0.5f, d.timeSec - 6.0f)) {
            d.telegraphed = true;
            if (d.kind != DisasterKind::Rain) {
                out.disasterTelegraphKind = static_cast<int>(d.kind);
                out.disasterTelegraphEdge = d.edge;
                out.disasterTelegraphLabel = d.label;
            }
        }
    }

    // Fire scheduled disasters
    for (auto& d : activeLevel_.disasters) {
        if (!d.triggered && obj_.elapsedSec >= d.timeSec) {
            d.triggered = true;
            d.telegraphed = true;
            out.disasterTriggeredKind = static_cast<int>(d.kind);
            out.disasterTriggeredLabel = d.label;
            bannerMsg_ = "A.E.G.I.S. STRIKE: " + d.label + "!";
            bannerTimer_ = 4.2f;
            Logger::Instance().Info("Disaster triggered: " + d.label + " (t=" + std::to_string(obj_.elapsedSec) + "s)");

            if (d.kind == DisasterKind::Eruption) {
                eruptionTimer_ = std::max(eruptionTimer_, d.durationSec);
                activeEruptionRate_ = d.strength;
                renderCfg.eruptionRate = d.strength;
                out.impactTrauma = true;
                PushWhisper("Volcano awakening: pour Water or cast [1] Petrify on the magma stream!", 1, 6.0f);
            } else if (d.kind == DisasterKind::Tsunami) {
                out.triggerTsunami = true;
                out.tsunamiEdge = d.edge;
                out.tsunamiHeight = d.strength;
                out.impactTrauma = true;
                PushWhisper("The sea recedes! Cast [4] Cryo-Lock or raise an [3] Uplift seawall!", 2, 6.0f);
            } else if (d.kind == DisasterKind::Wildfire) {
                float wx = d.targetX;
                float wz = d.targetZ;
                if (d.targetVillageIdx >= 0 && d.targetVillageIdx < static_cast<int>(hf.stats.villages.size())) {
                    const auto& tv = hf.stats.villages[static_cast<size_t>(d.targetVillageIdx)];
                    wx = tv.center.x;
                    wz = tv.center.z;
                } else if (std::abs(wx) < 0.01f && std::abs(wz) < 0.01f) {
                    wx = hf.stats.villageSpot.x;
                    wz = hf.stats.villageSpot.z;
                }
                // Snap stale/ocean wildfire coordinates onto nearest dry village grove terrain so wildfires always ignite cleanly
                if (hf.SampleHeight(wx, wz) <= hf.params.seaLevel + 0.8f) {
                    size_t bestVi = 0;
                    float bestD = 1e9f;
                    for (size_t vi = 0; vi < hf.stats.villages.size(); ++vi) {
                        float dd = glm::length(glm::vec2(hf.stats.villages[vi].center.x - wx, hf.stats.villages[vi].center.z - wz));
                        if (dd < bestD) { bestD = dd; bestVi = vi; }
                    }
                    if (!hf.stats.villages.empty()) {
                        wx = hf.stats.villages[bestVi].center.x;
                        wz = hf.stats.villages[bestVi].center.z;
                    } else {
                        wx = hf.stats.villageSpot.x;
                        wz = hf.stats.villageSpot.z;
                    }
                }
                out.powers.push_back(PendingPowerDispatch{7, wx, wz, std::max(d.strength, 14.0f)});
                PushWhisper("Wildfire igniting near the palms! Quench with [2] Rain or Water!", 1, 5.5f);
            } else if (d.kind == DisasterKind::Rain) {
                rainTimer_ = std::max(rainTimer_, d.durationSec);
                renderCfg.rainRate = 0.25f;
            }
        }
    }

    // Evaluate multi-village GPU hazard probes (up to 3 villages per island)
    const size_t vCount = std::clamp<size_t>(hf.stats.villages.size(), 1, 3);
    if (villageHps_.size() != vCount) villageHps_.assign(vCount, 100.0f);
    if (villageSafes_.size() != vCount) villageSafes_.assign(vCount, true);

    float avgHp = 0.0f;
    bool allSafe = true;
    obj_.activeHazard = "Safe";
    for (size_t vi = 0; vi < vCount; ++vi) {
        if (villageHps_[vi] <= 0.01f) {
            villageSafes_[vi] = false;
            continue;
        }
        const glm::vec4 vh = probes.villageHazards[vi];
        float dmgRate = 0.0f;
        if (vh.y > 0.05f) {
            dmgRate += 22.0f;
            obj_.activeHazard = "LAVA THREAT!";
        } else if (vh.x > 0.90f && renderCfg.stillWaterTimer <= 0.25f) {
            dmgRate += 14.0f;
            obj_.activeHazard = "FLOODING!";
        } else if (vh.z > 0.20f) {
            dmgRate += 12.0f;
            obj_.activeHazard = "WILDFIRE!";
        }
        villageSafes_[vi] = (dmgRate <= 0.01f);
        if (!villageSafes_[vi]) allSafe = false;
        if (dmgRate > 0.0f && !sandboxMode_) {
            villageHps_[vi] = std::max(0.0f, villageHps_[vi] - dmgRate * dt);
        } else if (villageHps_[vi] < 100.0f) {
            villageHps_[vi] = std::min(100.0f, villageHps_[vi] + 1.2f * dt);
        }
        avgHp += villageHps_[vi];
    }
    obj_.villageHp = avgHp / static_cast<float>(vCount);
    obj_.villageSafe = allSafe;

    // Step living Villagers, Shaman Expeditions, Canoes, Seabirds & Totem Crystals!
    std::vector<bool> prevBlocked(villagers_.Totems().size(), false);
    for (size_t i = 0; i < villagers_.Totems().size(); ++i) {
        prevBlocked[i] = villagers_.Totems()[i].hasBlockedGap;
    }
    if (bridgeFeatAwarded_.size() != villagers_.Totems().size()) {
        bridgeFeatAwarded_.assign(villagers_.Totems().size(), false);
    }
    auto vilOut = villagers_.StepTick(dt, hf, probes.walkMaskBits, villageHps_, villageSafes_);
    for (size_t vi = 0; vi < villageHps_.size() && vi < vilOut.villageRepairHp.size(); ++vi) {
        if (vi < villageSafes_.size() && villageSafes_[vi] && villageHps_[vi] > 0.01f) {
            villageHps_[vi] = std::min(100.0f, villageHps_[vi] + vilOut.villageRepairHp[vi] * repairRateScale_);
        }
    }
    if (kaiAlertCooldown_ > 0.0f) kaiAlertCooldown_ = std::max(0.0f, kaiAlertCooldown_ - dt);
    bool anyThreat = !allSafe;
    if (anyThreat && kaiAlertCooldown_ <= 0.0f) {
        kaiAlertCooldown_ = 12.0f;
        if (std::strcmp(obj_.activeHazard, "FLOODING!") == 0) {
            SetKai("Flooding! Cast [4] Cryo-Lock or raise a Sand / [3] Uplift seawall around the coast!", 2);
        } else if (std::strcmp(obj_.activeHazard, "WILDFIRE!") == 0) {
            SetKai("Wildfire near the outpost! Cast [2] Rainstorm or pour Ocean Water [LMB->RMB] to quench it!", 2);
        } else {
            SetKai("Molten lava approaching! Cast [1] Petrify or pour Water [LMB->RMB] to forge an Obsidian dam!", 2);
        }
    }
    for (size_t i = 0; i < villagers_.Totems().size() && i < prevBlocked.size(); ++i) {
        if (metricsValid && obj_.elapsedSec >= 1.5f
            && renderCfg.stillWaterTimer <= 0.01f && prevBlocked[i]
            && villagers_.Totems()[i].pathLinked && !bridgeFeatAwarded_[i] && !sandboxMode_) {
            bridgeFeatAwarded_[i] = true;
            ++engineeringFeats_;
            devotion_ = std::min(100.0f, devotion_ + 20.0f);
            bannerMsg_ = "BRIDGE LINKED! Pathfinders advancing to Terra-Relay!";
            bannerTimer_ = 4.0f;
            PushCallout(villagers_.Totems()[i].pos + glm::vec3(0.0f, 11.0f, 0.0f),
                        "BRIDGE LINKED! +20 Resonance", glm::vec3(1.0f, 0.85f, 0.35f), 2.8f);
            PushWhisper("Safe causeway forged! Pathfinders advancing to " + villagers_.Totems()[i].name + ".", 0, 5.0f);
        }
    }
    if (metricsValid && obj_.elapsedSec >= 2.0f && !baselineObsidianCaptured_) {
        baselineObsidianCells_ = obsidianCells;
        lastObsidianMilestone_ = obsidianCells;
        baselineObsidianCaptured_ = true;
    }
    if (!sandboxMode_ && metricsValid && baselineObsidianCaptured_ && obsidianCells >= lastObsidianMilestone_ + 280u) {
        lastObsidianMilestone_ += 280u;
        ++engineeringFeats_;
        ++powerCharges_[0];
        ++powerCharges_[2];
        devotion_ = std::min(100.0f, devotion_ + 18.0f);
        bannerMsg_ = "OBSIDIAN DAM FORGED! (+1 Petrify & +1 Uplift Charge)";
        bannerTimer_ = 4.2f;
        PushCallout(hf.stats.breachSpot + glm::vec3(0.0f, 10.0f, 0.0f),
                    "OBSIDIAN DAM! +18 Resonance", glm::vec3(0.55f, 0.82f, 1.0f), 2.8f);
        PushWhisper("Obsidian Dam forged! Gained +1 Petrify & +1 Uplift charge.", 3, 5.0f);
        SetKai("Great engineering! Quenching magma forged an Obsidian Dam! +1 Petrify & +1 Uplift charged!", 3);
    }
    for (int slot : vilOut.newlyAwakenedTotemPowers) {
        if (slot >= 0 && slot < 5 && !sandboxMode_) {
            powerCharges_[slot] += 2;
        }
        devotion_ = std::min(100.0f, devotion_ + 30.0f);
        out.totemJustAwakened = true;
        bannerMsg_ = "TERRA-RELAY ONLINE! Colony Expanded & +2 Tech Charges!";
        bannerTimer_ = 4.5f;
        PushWhisper("Terra-Relay synchronized! +2 Tech charges & +30 Resonance granted.", 3, 5.5f);
        SetKai("Relay online! Colony Pathfinders secured the pylon - new Geo-Core Tech charges ready!", 3);
    }
    for (const auto& pos : vilOut.newlyAwakenedPositions) {
        out.powers.push_back(PendingPowerDispatch{9, pos.x, pos.z, 36.0f});
        PushCallout(pos + glm::vec3(0.0f, 14.0f, 0.0f), "RELAY ONLINE! +30 Resonance", glm::vec3(0.32f, 0.94f, 1.0f), 3.0f);
    }

    // Passive Resonance accumulation from surviving colony, synced relays & green biosphere
    if (!sandboxMode_) {
        float devRate = 0.55f + 1.15f * static_cast<float>(villagers_.AwakenedTotemCount())
                      + (obj_.vegetationPct >= 30.0f ? 0.65f : 0.0f);
        devotion_ = std::min(100.0f, devotion_ + devRate * dt);
    }
    if (vilOut.passageJustOpened) {
        bannerMsg_ = "ALL TERRA-RELAYS ONLINE! EVACUATION GATE STABILIZED!";
        bannerTimer_ = 5.0f;
    }
    for (int slot : vilOut.rechargedTotemPowers) {
        if (slot >= 0 && slot < 5 && !sandboxMode_) {
            ++powerCharges_[slot];
        }
    }

    // Evaluate primary BFS path + aggregate totem link status (only from living outposts)
    obj_.totemLinked = false;
    if (!villageHps_.empty() && villageHps_[0] > 0.01f) {
        obj_.totemLinked = HasSafeWalkablePath64(
            probes.walkMaskBits,
            glm::vec2(hf.stats.villageSpot.x, hf.stats.villageSpot.z),
            glm::vec2(hf.stats.totemSpot.x, hf.stats.totemSpot.z),
            hf.params.worldSize,
            &safePathXZ_);
    }

    if (!obj_.totemLinked) {
        for (const auto& tr : villagers_.Totems()) {
            if (tr.pathLinked) {
                obj_.totemLinked = true;
                safePathXZ_ = tr.bfsPathXZ;
                break;
            }
        }
    }

    if (!initialLinkChecked_ && metricsValid) {
        initialLinkChecked_ = true;
        if (obj_.totemLinked) {
            // Relay already started linked on dry land: don't trigger a spurious frame-1 banner/free-charge burst!
            totemBonusAwarded_ = true;
        }
    }
    if (obj_.totemLinked && !totemBonusAwarded_ && initialLinkChecked_ && renderCfg.stillWaterTimer <= 0.01f) {
        totemBonusAwarded_ = true;
        ++powerCharges_[0];
        ++powerCharges_[1];
        bannerMsg_ = "PATHFINDERS DISPATCHED! Safe route linked to Terra-Relay!";
        bannerTimer_ = 4.2f;
        PushWhisper("Safe route linked to Terra-Relay! +1 Petrify & +1 Rainstorm.", 3, 4.5f);
    }

    // Advance 5-step Guided Awakening on L01 (when interactive — disasters stay PAUSED during Steps 0..2 so new players build a wall first!)
    if (activeLevel_.id == "L01" && !sandboxMode_ && tutorial_.guidedActive && !tutorial_.dismissed) {
        if (tutorial_.guidedStep == 0 && tutorial_.inhaledElement) {
            tutorial_.guidedStep = 1;
            bannerMsg_ = "GREAT! Now Hold RIGHT-CLICK between the volcano & outpost to pour a sand wall!";
            bannerTimer_ = 4.5f;
        } else if (tutorial_.guidedStep == 1 && tutorial_.exhaledElement) {
            tutorial_.guidedStep = 2;
            tutorial_.castPower = false;
            bannerMsg_ = "WALL STARTED! Press [3] UPLIFT and click the slope to raise a basalt barrier!";
            bannerTimer_ = 4.5f;
        } else if (tutorial_.guidedStep == 2 && tutorial_.castPower) {
            tutorial_.guidedStep = 3;
            tutorial_.castPower = false; // Reset so Step 3 waits for an eruption-phase power cast
            bannerMsg_ = "DEFENSES READY! A.E.G.I.S. magma strike starting in 12s - use [1] Petrify on lava!";
            bannerTimer_ = 5.0f;
            PushWhisper("Defenses ready! A.E.G.I.S. magma strike inbound in 12s - prepare [1] Petrify!", 1, 5.2f);
        } else if (tutorial_.guidedStep == 3 && ((obj_.elapsedSec >= 14.0f && tutorial_.castPower) || obj_.elapsedSec >= 34.0f)) {
            tutorial_.guidedStep = 4;
        } else if (tutorial_.guidedStep == 4 && (renderCfg.stillWaterTimer > 0.1f || obj_.elapsedSec >= 55.0f)) {
            tutorial_.guidedStep = 5;
        }
    }

    float landCellsEst = std::max(hf.stats.landFraction * static_cast<float>(hf.params.gridResolution * hf.params.gridResolution), 1.0f);
    obj_.vegetationPct = std::clamp((static_cast<float>(vegCells) / landCellsEst) * 100.0f, 0.0f, 100.0f);

    if (allowWinLose && !sandboxMode_) {
        bool anyAlive = false;
        for (float hp : villageHps_) {
            if (hp > 0.01f) { anyAlive = true; break; }
        }
        if (!anyAlive) {
            mode_ = GameMode::Defeat;
            out.levelJustLost = true;
            bannerMsg_ = "ALL OUTPOSTS OVERWHELMED - Press Retry to reclaim the sector!";
            bannerTimer_ = 8.0f;
        } else if (obj_.elapsedSec >= activeLevel_.durationSec) {
            const bool allRelaysOnline = (villagers_.TotalTotemCount() > 0 && villagers_.AwakenedTotemCount() >= villagers_.TotalTotemCount());
            const bool realLandLink = obj_.totemLinked && (renderCfg.stillWaterTimer <= 0.01f);
            bool linkOk = !activeLevel_.requireTotemLink || allRelaysOnline || realLandLink;
            if (linkOk) {
                int stars = 1;
                if (obj_.villageHp >= 75.0f) ++stars;
                if ((obj_.villageHp >= 92.0f && obj_.vegetationPct >= activeLevel_.targetVegPct)
                    || (obj_.villageHp >= 85.0f && engineeringFeats_ >= 1)) ++stars;
                obj_.starsEarned = stars;
                if (activeLevelIdx_ < bestStars_.size()) {
                    bestStars_[activeLevelIdx_] = std::max(bestStars_[activeLevelIdx_], stars);
                    SaveProgress();
                }
                mode_ = GameMode::Victory;
                out.levelJustWon = true;
                bannerMsg_ = "ARCHIPELAGO SAVED! (" + std::to_string(stars) + "/3 Stars)";
                bannerTimer_ = 8.0f;
            }
        }
    }

    return out;
}

} // namespace primordia::game
