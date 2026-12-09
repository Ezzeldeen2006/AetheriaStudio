#include "game/VillagerSystem.hpp"

#include "game/Objectives.hpp"

#include <algorithm>
#include <cmath>

namespace primordia::game {

namespace {

float Rand01(uint32_t& s) noexcept {
    s ^= s << 13u;
    s ^= s >> 17u;
    s ^= s << 5u;
    return static_cast<float>(s & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

float WrapAngleDiff(float target, float current) noexcept {
    float d = target - current;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return d;
}

} // namespace

void VillagerSystem::InitializeFromIsland(const sim::IslandHeightfield& hf) {
    villages_ = hf.stats.villages;
    totems_.clear();
    agents_.clear();
    passageOpen_ = false;
    priorityTotemIdx_ = -1;
    zealTimer_ = 0.0f;
    rngState_ = static_cast<uint32_t>(hf.params.seed * 2654435761ULL) ^ 0xA511E9B3u;
    if (rngState_ == 0u) rngState_ = 1337u;

    for (const auto& ts : hf.stats.totems) {
        TotemRuntimeState st;
        st.powerSlot = ts.powerSlot;
        st.pos = ts.pos;
        st.color = ts.color;
        st.name = ts.name;
        totems_.push_back(std::move(st));
    }

    const glm::vec3 tribeTints[3] = {
        {0.92f, 0.42f, 0.16f}, // Warm Terracotta Ochre
        {0.20f, 0.78f, 0.82f}, // Lagoon Turquoise
        {0.88f, 0.72f, 0.22f}  // Sunlit Gold
    };

    // 1. Settlers per Village (10 per settlement)
    for (int vi = 0; vi < static_cast<int>(villages_.size()); ++vi) {
        const auto& v = villages_[vi];
        for (int s = 0; s < 10; ++s) {
            LivingAgent a;
            a.role = AgentRole::Settler;
            a.homeVillageIdx = vi;
            float ang = (static_cast<float>(s) / 10.0f) * 6.2831853f + Rand01(rngState_) * 0.4f;
            float r = 2.8f + Rand01(rngState_) * 6.5f;
            a.pos = glm::vec3(v.center.x + std::cos(ang) * r, v.center.y, v.center.z + std::sin(ang) * r);
            a.yawRad = ang + 1.57f;
            a.scale = 1.32f + Rand01(rngState_) * 0.24f;
            a.phase = Rand01(rngState_) * 6.2831853f;
            a.animState = (s % 3 == 0) ? 0 : 1;
            a.torchGlow = (s % 4 == 0) ? 0.65f : 0.0f;
            a.tint = tribeTints[vi % 3];
            a.wanderTargetXZ = glm::vec2(a.pos.x, a.pos.z);
            a.waitTimer = Rand01(rngState_) * 2.5f;
            agents_.push_back(a);
        }
    }

    // 2. Shaman Expedition Squads (5 torch-bearing Shamans per Totem Shrine)
    for (int ti = 0; ti < static_cast<int>(totems_.size()); ++ti) {
        int homeV = 0;
        if (!villages_.empty()) {
            float bestD = 1e9f;
            for (int vi = 0; vi < static_cast<int>(villages_.size()); ++vi) {
                float d = glm::length(glm::vec2(villages_[vi].center.x - totems_[ti].pos.x,
                                                villages_[vi].center.z - totems_[ti].pos.z));
                if (d < bestD) {
                    bestD = d;
                    homeV = vi;
                }
            }
        }
        totems_[ti].linkedVillageIdx = homeV;
        glm::vec3 vPos = villages_.empty() ? glm::vec3(0.0f) : villages_[homeV].center;

        for (int k = 0; k < 5; ++k) {
            LivingAgent sh;
            sh.role = AgentRole::Shaman;
            sh.homeVillageIdx = homeV;
            sh.targetTotemIdx = ti;
            sh.ritualSlot = k;
            float ang = (static_cast<float>(k) / 5.0f) * 6.2831853f;
            sh.pos = glm::vec3(vPos.x + std::cos(ang) * 3.5f, vPos.y, vPos.z + std::sin(ang) * 3.5f);
            sh.yawRad = ang;
            sh.scale = 1.56f; // Heroic masked Shamans with glowing staff & headdress!
            sh.phase = static_cast<float>(k) * 0.9f;
            sh.animState = 0;
            sh.torchGlow = 1.0f; // Blazing shaman torch!
            sh.tint = totems_[ti].color;
            agents_.push_back(sh);
        }
    }

    // 3. Outrigger Canoes anchored near each Village Lagoon Pier
    for (int vi = 0; vi < static_cast<int>(villages_.size()); ++vi) {
        const auto& v = villages_[vi];
        LivingAgent canoe;
        canoe.role = AgentRole::Canoe;
        canoe.homeVillageIdx = vi;
        float sideOff = 7.5f;
        float fwdOff  = 11.5f;
        float cYaw = v.pierYawRad;
        glm::vec2 fwd(std::sin(cYaw), std::cos(cYaw));
        glm::vec2 side(fwd.y, -fwd.x);
        glm::vec2 cXZ = glm::vec2(v.pierPos.x, v.pierPos.z) + fwd * fwdOff + side * sideOff;
        canoe.pos = glm::vec3(cXZ.x, hf.params.seaLevel, cXZ.y);
        canoe.yawRad = cYaw + 0.55f;
        canoe.scale = 1.05f;
        canoe.phase = static_cast<float>(vi) * 1.7f;
        canoe.animState = 4;
        canoe.tint = tribeTints[vi % 3];
        agents_.push_back(canoe);
    }

    // 4. Tropical Seabirds soaring high over volcano peaks & bays (16 birds)
    for (int b = 0; b < 16; ++b) {
        LivingAgent bird;
        bird.role = AgentRole::Seabird;
        float ang = (static_cast<float>(b) / 16.0f) * 6.2831853f;
        float rad = 26.0f + (b % 4) * 12.0f;
        glm::vec3 anchor = (b % 3 == 0 && hf.stats.hasSecondVolcano) ? hf.stats.calderaCenterB : hf.stats.calderaCenter;
        bird.pos = glm::vec3(anchor.x + std::cos(ang) * rad, 34.0f + (b % 5) * 4.5f, anchor.z + std::sin(ang) * rad);
        bird.yawRad = ang + 1.57f;
        bird.scale = 0.85f + (b % 3) * 0.12f;
        bird.phase = static_cast<float>(b) * 0.73f;
        bird.animState = 5;
        bird.tint = glm::vec3(0.96f, 0.94f, 0.88f);
        bird.ritualSlot = b;
        agents_.push_back(bird);
    }

    // 5. Floating Spinning Totem Crystals (1 per Totem Shrine)
    for (int ti = 0; ti < static_cast<int>(totems_.size()); ++ti) {
        LivingAgent crys;
        crys.role = AgentRole::TotemCrystal;
        crys.targetTotemIdx = ti;
        crys.pos = totems_[ti].pos + glm::vec3(0.0f, 6.4f, 0.0f);
        crys.scale = 1.0f;
        crys.phase = static_cast<float>(ti) * 1.3f;
        crys.animState = 6;
        crys.torchGlow = 0.45f; // Dormant soft glow; jumps to 1.8 when awakened!
        crys.tint = totems_[ti].color;
        agents_.push_back(crys);
    }

    RebuildGpuBuffer();
}

void VillagerSystem::SetPriorityTotem(int idx) noexcept {
    if (idx < 0 || idx >= static_cast<int>(totems_.size())) {
        priorityTotemIdx_ = -1;
        return;
    }
    if (!totems_[idx].awakened) {
        priorityTotemIdx_ = idx;
        zealTimer_ = std::max(zealTimer_, 6.0f);
    }
}

VillagerTickResult VillagerSystem::StepTick(
    float dt,
    const sim::IslandHeightfield& hf,
    const uint32_t walkMaskBits[128],
    const std::vector<float>& villageHps,
    const std::vector<bool>& villageSafe) {
    VillagerTickResult result;
    if (zealTimer_ > 0.0f) {
        zealTimer_ = std::max(0.0f, zealTimer_ - dt);
    }
    if (priorityTotemIdx_ >= 0 && priorityTotemIdx_ < static_cast<int>(totems_.size()) && totems_[priorityTotemIdx_].awakened) {
        priorityTotemIdx_ = -1;
    }

    // 1. Update live BFS paths from nearest living Village to each Totem Shrine
    for (int ti = 0; ti < static_cast<int>(totems_.size()); ++ti) {
        auto& tot = totems_[ti];
        tot.pathLinked = false;
        std::vector<glm::vec2> bestPath;
        int bestVil = tot.linkedVillageIdx;
        size_t bestLen = 999999;

        for (int vi = 0; vi < static_cast<int>(villages_.size()); ++vi) {
            if (vi < static_cast<int>(villageHps.size()) && villageHps[vi] <= 0.01f) continue;
            std::vector<glm::vec2> cand;
            if (HasSafeWalkablePath64(
                    walkMaskBits,
                    glm::vec2(villages_[vi].center.x, villages_[vi].center.z),
                    glm::vec2(tot.pos.x, tot.pos.z),
                    hf.params.worldSize,
                    &cand)) {
                if (cand.size() < bestLen) {
                    bestLen = cand.size();
                    bestPath = std::move(cand);
                    bestVil = vi;
                }
            }
        }
        if (!bestPath.empty()) {
            tot.pathLinked = true;
            tot.hasBlockedGap = false;
            tot.linkedVillageIdx = bestVil;
            tot.bfsPathXZ = std::move(bestPath);
        } else if (!villages_.empty()) {
            int srcVil = tot.linkedVillageIdx;
            if (srcVil < 0 || srcVil >= static_cast<int>(villages_.size())
                || (srcVil < static_cast<int>(villageHps.size()) && villageHps[srcVil] <= 0.01f)) {
                srcVil = -1;
                for (int vi = 0; vi < static_cast<int>(villages_.size()); ++vi) {
                    if (vi >= static_cast<int>(villageHps.size()) || villageHps[vi] > 0.01f) {
                        srcVil = vi;
                        break;
                    }
                }
            }
            if (srcVil >= 0) {
                tot.hasBlockedGap = FindClosestBlockedGap64(
                    walkMaskBits,
                    glm::vec2(villages_[srcVil].center.x, villages_[srcVil].center.z),
                    glm::vec2(tot.pos.x, tot.pos.z),
                    hf.params.worldSize,
                    tot.blockedGapXZ);
            } else {
                tot.hasBlockedGap = false;
            }
        }

        if (tot.awakened && tot.pathLinked) {
            tot.rechargeTimer += dt;
            if (tot.rechargeTimer >= 26.0f) {
                tot.rechargeTimer = 0.0f;
                result.rechargedTotemPowers.push_back(tot.powerSlot);
            }
        }
    }

    // Track shamans already arrived at each Totem for ritual progress
    std::vector<int> shamansDancingAtTotem(totems_.size(), 0);
    result.villageRepairHp.assign(villages_.size(), 0.0f);

    // 2. Step every living agent with real-time Utility AI evaluation
    for (auto& a : agents_) {
        a.phase += dt * 4.2f;

        if (a.role == AgentRole::Settler) {
            int vi = std::clamp(a.homeVillageIdx, 0, std::max(static_cast<int>(villages_.size()) - 1, 0));
            bool alive = (vi < static_cast<int>(villageHps.size())) ? (villageHps[vi] > 0.01f) : true;
            bool safe  = (vi < static_cast<int>(villageSafe.size())) ? villageSafe[vi] : true;
            float hp   = (vi < static_cast<int>(villageHps.size())) ? villageHps[vi] : 100.0f;
            if (!alive) {
                a.animState = 3;
                a.aiAction = UtilityAction::FleeDanger;
                a.aiScore = 1.0f;
                continue;
            }

            // Evaluate Utility curves
            float uFlee = !safe ? 0.95f : 0.0f;
            float uRepair = (safe && hp < 92.0f) ? (0.65f + (100.0f - hp) * 0.003f) : 0.0f;
            float uCelebrate = (safe && zealTimer_ > 0.1f) ? 0.84f : 0.0f;
            float uGather = safe ? 0.48f : 0.0f;

            if (uFlee >= uRepair && uFlee >= uCelebrate && uFlee >= uGather) {
                a.aiAction = UtilityAction::FleeDanger;
                a.aiScore = uFlee;
            } else if (uCelebrate >= uRepair && uCelebrate >= uGather) {
                a.aiAction = UtilityAction::Celebrate;
                a.aiScore = uCelebrate;
            } else if (uRepair >= uGather) {
                a.aiAction = UtilityAction::RepairVillage;
                a.aiScore = std::min(uRepair, 0.92f);
            } else {
                a.aiAction = UtilityAction::Gather;
                a.aiScore = uGather;
            }

            const glm::vec3 home = villages_.empty() ? glm::vec3(0.0f) : villages_[vi].center;
            if (a.aiAction == UtilityAction::FleeDanger) {
                // Panic-flee toward highest dry walkable ground (never sprint into deep ocean or out of bounds!)
                a.animState = 3;
                float halfBound = hf.params.worldSize * 0.5f - 20.0f;
                glm::vec2 bestDir(0.0f);
                float bestScore = -1e6f;
                for (int k = 0; k < 8; ++k) {
                    float ang = static_cast<float>(k) * (6.2831853f / 8.0f);
                    glm::vec2 dir(std::cos(ang), std::sin(ang));
                    glm::vec2 cand = glm::vec2(a.pos.x, a.pos.z) + dir * 7.0f;
                    if (std::abs(cand.x) > halfBound || std::abs(cand.y) > halfBound) continue;
                    float ch = hf.SampleHeight(cand.x, cand.y);
                    if (ch <= hf.params.seaLevel + 0.6f) continue;
                    float awayDot = glm::dot(dir, glm::normalize(glm::vec2(a.pos.x - home.x, a.pos.z - home.z) + glm::vec2(1e-3f)));
                    float score = ch * 0.6f + awayDot * 3.0f;
                    if (score > bestScore) {
                        bestScore = score;
                        bestDir = dir;
                    }
                }
                if (glm::length(bestDir) > 0.1f) {
                    a.pos.x = std::clamp(a.pos.x + bestDir.x * 5.2f * dt, -halfBound, halfBound);
                    a.pos.z = std::clamp(a.pos.z + bestDir.y * 5.2f * dt, -halfBound, halfBound);
                    a.yawRad += WrapAngleDiff(std::atan2(bestDir.x, bestDir.y), a.yawRad) * std::min(1.0f, dt * 8.0f);
                }
            } else {
                if (a.aiAction == UtilityAction::RepairVillage && vi < static_cast<int>(result.villageRepairHp.size())) {
                    // 10 settlers * 0.08 HP/s = +0.8 HP/s max safe-only repair
                    result.villageRepairHp[vi] += 0.08f * dt;
                }
                glm::vec2 curXZ(a.pos.x, a.pos.z);
                glm::vec2 delta = a.wanderTargetXZ - curXZ;
                float dist = glm::length(delta);
                if (dist > 0.6f) {
                    a.animState = (a.aiAction == UtilityAction::Celebrate) ? 2 : 1;
                    glm::vec2 dir = delta / dist;
                    float spd = (a.aiAction == UtilityAction::RepairVillage) ? 3.2f : 2.4f;
                    a.pos.x += dir.x * spd * dt;
                    a.pos.z += dir.y * spd * dt;
                    a.yawRad += WrapAngleDiff(std::atan2(dir.x, dir.y), a.yawRad) * std::min(1.0f, dt * 7.0f);
                } else {
                    a.animState = (a.aiAction == UtilityAction::Celebrate) ? 2 : 0;
                    a.waitTimer -= dt;
                    if (a.waitTimer <= 0.0f) {
                        a.waitTimer = 1.6f + Rand01(rngState_) * 2.8f;
                        if (a.aiAction == UtilityAction::RepairVillage) {
                            float ang = Rand01(rngState_) * 6.2831853f;
                            a.wanderTargetXZ = glm::vec2(home.x + std::cos(ang) * 3.0f, home.z + std::sin(ang) * 3.0f);
                        } else if (Rand01(rngState_) < 0.22f && vi < static_cast<int>(villages_.size())) {
                            const auto& vp = villages_[vi].pierPos;
                            a.wanderTargetXZ = glm::vec2(vp.x, vp.z);
                        } else {
                            float ang = Rand01(rngState_) * 6.2831853f;
                            float rad = 2.4f + Rand01(rngState_) * 7.2f;
                            a.wanderTargetXZ = glm::vec2(home.x + std::cos(ang) * rad, home.z + std::sin(ang) * rad);
                        }
                    }
                }
            }
            a.pos.y = std::max(hf.SampleHeight(a.pos.x, a.pos.z), hf.params.seaLevel);
        } else if (a.role == AgentRole::Shaman) {
            int ti = a.targetTotemIdx;
            if (ti < 0 || ti >= static_cast<int>(totems_.size())) continue;
            const auto& tot = totems_[ti];
            glm::vec2 curXZ(a.pos.x, a.pos.z);
            glm::vec2 totXZ(tot.pos.x, tot.pos.z);

            float ritualAng = (static_cast<float>(a.ritualSlot) / 5.0f) * 6.2831853f;
            glm::vec2 ritualPt = totXZ + glm::vec2(std::cos(ritualAng), std::sin(ritualAng)) * 4.4f;
            float distToTotem = glm::length(curXZ - totXZ);

            if (distToTotem < 7.2f || (tot.awakened && distToTotem < 14.0f)) {
                a.aiAction = tot.awakened ? UtilityAction::Celebrate : UtilityAction::TotemRitual;
                a.aiScore = tot.awakened ? 0.85f : 0.92f;
                glm::vec2 toSlot = ritualPt - curXZ;
                float dSlot = glm::length(toSlot);
                if (dSlot > 0.45f) {
                    glm::vec2 dir = toSlot / dSlot;
                    a.pos.x += dir.x * 5.0f * dt;
                    a.pos.z += dir.y * 5.0f * dt;
                    a.animState = 1;
                    a.yawRad = std::atan2(dir.x, dir.y);
                } else {
                    a.animState = 2; // Ritual chant & dance!
                    glm::vec2 faceTot = totXZ - curXZ;
                    a.yawRad = std::atan2(faceTot.x, faceTot.y);
                    ++shamansDancingAtTotem[ti];
                }
            } else if (tot.pathLinked && tot.bfsPathXZ.size() >= 2) {
                a.aiAction = UtilityAction::TotemRitual;
                a.aiScore = 0.88f;
                // March along BFS waypoints toward Totem Shrine carrying blazing torches!
                a.animState = 1;
                size_t maxIdx = tot.bfsPathXZ.size() - 1;
                size_t idx = std::min(static_cast<size_t>(a.pathCursor), maxIdx);
                // Re-project onto nearest forward waypoint if path changed drastically (>18m away) so Shamans never cut across ocean!
                if (glm::length(tot.bfsPathXZ[idx] - curXZ) > 18.0f) {
                    float bestD = 1e9f;
                    size_t bestI = 0;
                    for (size_t pi = 0; pi <= maxIdx; ++pi) {
                        float pd = glm::length(tot.bfsPathXZ[pi] - curXZ);
                        if (pd < bestD) { bestD = pd; bestI = pi; }
                    }
                    idx = std::min(bestI + 1, maxIdx);
                    a.pathCursor = static_cast<float>(idx);
                }
                glm::vec2 wp = tot.bfsPathXZ[idx];
                glm::vec2 toWp = wp - curXZ;
                float dWp = glm::length(toWp);
                if (dWp < 1.6f && idx < maxIdx) {
                    a.pathCursor = static_cast<float>(idx + 1);
                } else if (dWp > 0.1f) {
                    glm::vec2 dir = toWp / dWp;
                    float marchSpd = 9.5f;
                    if (zealTimer_ > 0.0f || ti == priorityTotemIdx_) {
                        marchSpd *= 1.55f;
                    }
                    a.pos.x += dir.x * marchSpd * dt;
                    a.pos.z += dir.y * marchSpd * dt;
                    a.yawRad += WrapAngleDiff(std::atan2(dir.x, dir.y), a.yawRad) * std::min(1.0f, dt * 9.0f);
                }
            } else {
                // Wait near home village (or flee if village threatened) until player sculpts a safe bridge!
                int hvi = std::clamp(tot.linkedVillageIdx, 0, std::max(static_cast<int>(villageSafe.size()) - 1, 0));
                bool vSafe = (hvi < static_cast<int>(villageSafe.size())) ? villageSafe[hvi] : true;
                a.aiAction = vSafe ? UtilityAction::Gather : UtilityAction::FleeDanger;
                a.aiScore = vSafe ? 0.42f : 0.94f;
                a.animState = vSafe ? 0 : 3;
                if (tot.linkedVillageIdx < static_cast<int>(villages_.size())) {
                    const glm::vec3 vh = villages_[tot.linkedVillageIdx].center;
                    glm::vec2 waitPt(vh.x + std::cos(ritualAng) * 3.8f, vh.z + std::sin(ritualAng) * 3.8f);
                    // Never strand Pathfinders over deep ocean if a Cryo-Lock bridge thaws mid-crossing
                    if (hf.SampleHeight(a.pos.x, a.pos.z) < hf.params.seaLevel - 0.5f) {
                        a.pos.x = waitPt.x;
                        a.pos.z = waitPt.y;
                        a.pathCursor = 0.0f;
                    } else {
                        glm::vec2 toW = waitPt - curXZ;
                        if (glm::length(toW) > 1.0f) {
                            glm::vec2 dir = glm::normalize(toW);
                            a.pos.x += dir.x * 3.5f * dt;
                            a.pos.z += dir.y * 3.5f * dt;
                            a.animState = 1;
                            a.yawRad = std::atan2(dir.x, dir.y);
                        }
                    }
                }
            }
            a.pos.y = std::max(hf.SampleHeight(a.pos.x, a.pos.z), hf.params.seaLevel);
        } else if (a.role == AgentRole::Canoe) {
            a.animState = 4;
            a.bankRad = std::sin(a.phase * 0.45f) * 0.08f;
        } else if (a.role == AgentRole::Seabird) {
            a.animState = 5;
            float orbitSpd = 0.24f + (a.ritualSlot % 3) * 0.04f;
            float ang = a.phase * (orbitSpd / 4.2f) + static_cast<float>(a.ritualSlot) * 0.39f;
            float rad = 28.0f + (a.ritualSlot % 4) * 11.0f;
            glm::vec3 anchor = (a.ritualSlot % 3 == 0 && hf.stats.hasSecondVolcano) ? hf.stats.calderaCenterB : hf.stats.calderaCenter;
            float nx = anchor.x + std::cos(ang) * rad;
            float nz = anchor.z + std::sin(ang) * rad;
            a.yawRad = std::atan2(nx - a.pos.x, nz - a.pos.z);
            a.pos.x = nx;
            a.pos.z = nz;
            a.pos.y = 33.0f + (a.ritualSlot % 5) * 4.2f + std::sin(ang * 2.0f) * 2.2f;
            a.bankRad = 0.28f;
        } else if (a.role == AgentRole::TotemCrystal) {
            int ti = a.targetTotemIdx;
            if (ti >= 0 && ti < static_cast<int>(totems_.size())) {
                const auto& tot = totems_[ti];
                a.animState = 6;
                a.yawRad += dt * (tot.awakened ? 2.4f : 0.7f);
                a.torchGlow = tot.awakened ? 1.85f : (0.45f + tot.ritualProgress * 1.1f);
                a.pos = tot.pos + glm::vec3(0.0f, 6.4f + std::sin(a.phase * 0.6f) * 0.45f, 0.0f);
            }
        }
    }

    // 3. Advance Totem Shaman Awakening Rituals & Dynamic Village Hut Construction
    for (int ti = 0; ti < static_cast<int>(totems_.size()); ++ti) {
        auto& tot = totems_[ti];
        if (!tot.awakened && shamansDancingAtTotem[ti] >= 3) {
            float ritualRate = (zealTimer_ > 0.0f || ti == priorityTotemIdx_) ? (dt / 2.2f) : (dt / 3.0f);
            tot.ritualProgress = std::min(1.0f, tot.ritualProgress + ritualRate);
            if (tot.ritualProgress >= 1.0f) {
                tot.awakened = true;
                tot.rechargeTimer = 0.0f;
                result.newlyAwakenedTotemPowers.push_back(tot.powerSlot);
                result.newlyAwakenedPositions.push_back(tot.pos);
            }
        }
        if (tot.awakened && tot.buildProgress < 1.0f) {
            tot.buildProgress = std::min(1.0f, tot.buildProgress + dt / 2.4f);
        }
    }
    if (!passageOpen_ && !totems_.empty() && AwakenedTotemCount() == static_cast<int>(totems_.size())) {
        passageOpen_ = true;
        result.passageJustOpened = true;
    }

    RebuildGpuBuffer();
    return result;
}

void VillagerSystem::RebuildGpuBuffer() {
    gpuAgents_.clear();
    gpuAgents_.reserve(agents_.size());

    auto packBucket = [&](AgentRole role, uint32_t& outOffset, uint32_t& outCount) {
        outOffset = static_cast<uint32_t>(gpuAgents_.size());
        for (const auto& a : agents_) {
            if (a.role != role) continue;
            rhi::AnimAgentGPU g;
            g.posYaw    = glm::vec4(a.pos, a.yawRad);
            g.scaleAnim = glm::vec4(a.scale, a.phase, static_cast<float>(a.animState), a.torchGlow);
            g.tintParam = glm::vec4(a.tint, a.bankRad);
            gpuAgents_.push_back(g);
        }
        outCount = static_cast<uint32_t>(gpuAgents_.size()) - outOffset;
    };

    // Pack Villagers (Settlers + Shamans) together in one bucket!
    ranges_.villagerOffset = 0u;
    for (const auto& a : agents_) {
        if (a.role != AgentRole::Settler && a.role != AgentRole::Shaman) continue;
        rhi::AnimAgentGPU g;
        g.posYaw    = glm::vec4(a.pos, a.yawRad);
        g.scaleAnim = glm::vec4(a.scale, a.phase, static_cast<float>(a.animState), a.torchGlow);
        g.tintParam = glm::vec4(a.tint, a.bankRad);
        gpuAgents_.push_back(g);
    }
    ranges_.villagerCount = static_cast<uint32_t>(gpuAgents_.size());

    packBucket(AgentRole::Canoe,        ranges_.canoeOffset,   ranges_.canoeCount);
    packBucket(AgentRole::Seabird,      ranges_.birdOffset,    ranges_.birdCount);
    packBucket(AgentRole::TotemCrystal, ranges_.crystalOffset, ranges_.crystalCount);
}

int VillagerSystem::AwakenedTotemCount() const noexcept {
    int c = 0;
    for (const auto& t : totems_) {
        if (t.awakened) ++c;
    }
    return c;
}

} // namespace primordia::game
