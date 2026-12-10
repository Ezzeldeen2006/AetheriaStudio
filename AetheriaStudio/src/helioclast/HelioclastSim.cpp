#include "helioclast/HelioclastSim.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace primordia::helioclast {

namespace {

constexpr float kPi = 3.14159265f;

float DistPointToSegment2D(glm::vec2 p, glm::vec2 a, glm::vec2 b, glm::vec2& outClosest) noexcept {
    glm::vec2 ab = b - a;
    float len2 = glm::dot(ab, ab);
    if (len2 < 1e-6f) {
        outClosest = a;
        return glm::length(p - a);
    }
    float t = std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
    outClosest = a + ab * t;
    return glm::length(p - outClosest);
}

float WrapAngleDiff(float target, float current) noexcept {
    float d = target - current;
    while (d > kPi) d -= 2.0f * kPi;
    while (d < -kPi) d += 2.0f * kPi;
    return d;
}

} // namespace

const char* RelicName(RelicKind k) noexcept {
    switch (k) {
        case RelicKind::SolarCapacitor:     return "Solar Capacitor";
        case RelicKind::CryoThermalLens:    return "Cryo-Thermal Lens";
        case RelicKind::ChromaticPiercer:   return "Chromatic Piercer";
        case RelicKind::AutoServoOverclock: return "Auto-Servo Overclock";
        case RelicKind::HeartAegis:         return "Heart Aegis";
        case RelicKind::OverdriveConduit:   return "Overdrive Conduit";
        default:                            return "Relic";
    }
}

const char* RelicDesc(RelicKind k) noexcept {
    switch (k) {
        case RelicKind::SolarCapacitor:     return "+18% global laser wattage across all beams";
        case RelicKind::CryoThermalLens:    return "+35% Thermal-Shock & Alchemy reaction damage + longer slow";
        case RelicKind::ChromaticPiercer:   return "+25% bonus damage vs color-shielded enemies & bosses";
        case RelicKind::AutoServoOverclock: return "-25% cooldown on Solar Flare, Nova & Orbital Strike";
        case RelicKind::HeartAegis:         return "+25 Heart HP immediately & -30% Heart breach damage";
        case RelicKind::OverdriveConduit:   return "+35% Lumen/sec income from Solar Collectors";
        default:                            return "";
    }
}

int HelioclastSim::TotalRelics() const noexcept {
    int sum = 0;
    for (int s : relicStacks_) sum += s;
    return sum;
}

void HelioclastSim::SetLux(const std::string& msg, int mood) {
    luxMessage_ = msg;
    luxMood_ = mood;
    ++luxRevision_;
}

int HelioclastSim::ConstructCost(ConstructKind kind) noexcept {
    switch (kind) {
        case ConstructKind::HeliostatMirror:  return 85;
        case ConstructKind::DispersionPrism:  return 135;
        case ConstructKind::FresnelCondenser: return 175;
        case ConstructKind::PhotoCollector:   return 120;
        case ConstructKind::DiffractionAmp:   return 190;
        case ConstructKind::ApexSingularity:  return 420;
        default:                              return 100;
    }
}

const char* HelioclastSim::ArenaName() const noexcept {
    if (isAIArena_) return arenaTitle_.c_str();
    switch (arenaIdx_) {
        case 1:  return "Twin Eclipse Foundry";
        case 2:  return "Shattered Prism Citadel";
        default: return "Solar Observatory";
    }
}

const char* HelioclastSim::AnomalyName(AnomalyKind kind) noexcept {
    switch (kind) {
        case AnomalyKind::BasaltHulk:       return "Basalt Hulk (Weak: Red IR)";
        case AnomalyKind::PhaseWraith:      return "Phase Wraith (Weak: Blue UV)";
        case AnomalyKind::HydraCluster:     return "Hydra Cluster (Weak: Green)";
        case AnomalyKind::UmbraStalker:     return "Umbra Stalker (Weak: White)";
        case AnomalyKind::ChromeSprinter:   return "Chrome Sprinter";
        case AnomalyKind::ShadowEater:      return "Shadow-Eater";
        case AnomalyKind::EclipseSovereign: return "ECLIPSE SOVEREIGN";
        default:                            return "Obsidian Shard";
    }
}

float HelioclastSim::DamageMultiplierFor(AnomalyKind kind, uint8_t beamMask, uint8_t bossWeakness) noexcept {
    uint8_t m = beamMask & 7u;
    bool hasR = (m & SpecRed) != 0;
    bool hasG = (m & SpecGreen) != 0;
    bool hasB = (m & SpecBlue) != 0;
    bool isWhite = (m == SpecWhite);

    switch (kind) {
        case AnomalyKind::BasaltHulk:
            if (isWhite) return 1.0f;
            return hasR ? 2.4f : 0.35f;
        case AnomalyKind::PhaseWraith:
            if (isWhite) return 1.0f;
            return hasB ? 2.5f : 0.35f;
        case AnomalyKind::HydraCluster:
            if (isWhite) return 1.0f;
            return hasG ? 2.4f : 0.45f;
        case AnomalyKind::UmbraStalker:
            return isWhite ? 2.6f : 0.40f;
        case AnomalyKind::EclipseSovereign:
            if (isWhite) return 1.15f;
            if ((m & bossWeakness) != 0) return 2.2f;
            return 0.35f;
        default:
            return isWhite ? 1.25f : 1.0f;
    }
}

void HelioclastSim::PushCallout(glm::vec3 pos, const std::string& text, glm::vec3 color, float life) {
    if (callouts_.size() >= 28) callouts_.erase(callouts_.begin());
    callouts_.push_back(FloatingCallout{pos, text, color, 0.0f, life});
}

void HelioclastSim::Initialize(int arenaIdx, bool sandboxMode) {
    arenaIdx_ = std::clamp(arenaIdx, 0, 2);
    sandboxMode_ = sandboxMode;
    endlessMode_ = false;
    autoStartWaves_ = true;
    waitingForFirstWave_ = true;
    mode_ = HelioMode::Playing;

    sunAngleDeg_ = 26.0f;
    heartHp_ = 100.0f;
    heartMaxHp_ = 100.0f;
    lumens_ = sandboxMode ? 99999 : 280;
    lumensPerSec_ = 0.0f;
    lumensAccum_ = 0.0f;
    wave_ = 1;
    waveActive_ = false;
    waveCountdown_ = 12.0f;
    spawnTimer_ = 0.0f;
    spawnQueue_.clear();

    solarFlareTimer_ = 0.0f;
    solarFlareCooldown_ = 0.0f;
    novaCooldown_ = 0.0f;
    orbitalCooldown_ = 0.0f;
    orbitalStrikeTimer_ = 0.0f;
    reactionPulseTimer_ = 0.0f;
    reactionAudioCooldown_ = 0.0f;
    bossDisruptCooldown_ = 0.0f;
    beamParticleTimer_ = 0.0f;

    comboCount_ = 0;
    comboTimer_ = 0.0f;
    onboarding_ = OnboardingState{};

    nextConstructId_ = 1;
    nextEnemyId_ = 1;
    selectedConstructId_ = -1;
    bestWaveReached_ = 0;
    bossesDefeated_ = 0;
    thermalShocksTotal_ = 0;
    highScore_ = 0;
    loadoutWattageMult_ = 1.0f;
    loadoutFlareDurMult_ = 1.0f;
    loadoutCdMult_ = 1.0f;

    isBossShowcase_ = false;
    isAIArena_ = false;
    arenaFitness_ = 90;
    arenaTitle_ = ArenaName();
    arenaPillarsXZ_.clear();
    tacticalPadsXZ_.clear();
    relicStacks_.fill(0);
    relicDraftOpen_ = false;
    luxRevision_ = 0;
    SetLux("Hi! I'm LUX! Enemies march down the glowing road in 12s - drag Mirrors to aim or click SEND NOW!", 1);

    constructs_.clear();
    enemies_.clear();
    callouts_.clear();
    BuildArenaLayout(arenaIdx_);
    SolveOptics();
}

glm::vec2 HelioclastSim::FindNearestLegalSpot(glm::vec2 desired, int ignoreConstructId) const noexcept {
    if (CanPlaceAt(desired, ignoreConstructId)) return desired;
    for (float rad = 2.5f; rad <= 30.0f; rad += 2.5f) {
        for (int a = 0; a < 12; ++a) {
            float ang = static_cast<float>(a) * (2.0f * kPi / 12.0f);
            glm::vec2 cand = desired + glm::vec2(std::cos(ang), std::sin(ang)) * rad;
            if (CanPlaceAt(cand, ignoreConstructId)) return cand;
        }
    }
    return desired;
}

void HelioclastSim::PlaceStarterRig() {
    float aRad = sunAngleDeg_ * (kPi / 180.0f);
    glm::vec2 dir1(std::cos(aRad), std::sin(aRad));
    // Scan along emitter 0's white beam axis first so the starter Dispersion Prism is ALWAYS lit even on AI arenas!
    glm::vec2 p1 = FindNearestLegalSpot(-dir1 * 24.0f);
    if (!emitters_.empty()) {
        const auto& em = emitters_[0];
        static constexpr float kDists[8] = {55.0f, 45.0f, 65.0f, 35.0f, 26.0f, 95.0f, 108.0f, 120.0f};
        for (float d : kDists) {
            glm::vec2 cand = em.posXZ + em.dirXZ * d;
            if (CanPlaceAt(cand, -1)) {
                p1 = cand;
                break;
            }
        }
    }
    OpticalConstruct prism;
    prism.id = nextConstructId_++;
    prism.kind = ConstructKind::DispersionPrism;
    prism.posXZ = p1;
    prism.yawRad = aRad + 0.14f;
    constructs_.push_back(prism);

    float prismYaw = prism.yawRad;
    glm::vec2 blueDir(std::cos(prismYaw + 0.30f), std::sin(prismYaw + 0.30f));

    // Scan directly along the refracted blue beam so the starter Mirror ALWAYS spawns lit!
    glm::vec2 mirPos = FindNearestLegalSpot(p1 + blueDir * 24.0f);
    static constexpr float kMirDists[7] = {20.0f, 26.0f, 32.0f, 15.0f, 38.0f, 44.0f, 12.0f};
    for (float d : kMirDists) {
        glm::vec2 cand = p1 + blueDir * d;
        if (CanPlaceAt(cand, -1)) {
            mirPos = cand;
            break;
        }
    }
    OpticalConstruct mir;
    mir.id = nextConstructId_++;
    mir.kind = ConstructKind::HeliostatMirror;
    mir.posXZ = mirPos;
    mir.yawRad = prismYaw - 1.38f;
    constructs_.push_back(mir);
    selectedConstructId_ = mir.id;

    OpticalConstruct col;
    col.id = nextConstructId_++;
    col.kind = ConstructKind::PhotoCollector;
    col.posXZ = FindNearestLegalSpot(glm::vec2(-std::sin(aRad), std::cos(aRad)) * 28.0f);
    col.yawRad = 0.0f;
    constructs_.push_back(col);
}

void HelioclastSim::BuildTacticalPads() {
    tacticalPadsXZ_.clear();
    for (const auto& lane : lanes_) {
        for (size_t wi = 1; wi + 1 < lane.size(); ++wi) {
            glm::vec2 prev = lane[wi - 1];
            glm::vec2 cur = lane[wi];
            glm::vec2 nxt = lane[wi + 1];
            glm::vec2 tang = glm::normalize(nxt - prev);
            glm::vec2 norm(-tang.y, tang.x);
            for (float side : {-1.0f, 1.0f}) {
                glm::vec2 cand = cur + norm * (side * 12.0f);
                bool farEnough = true;
                for (const auto& ex : tacticalPadsXZ_) {
                    if (glm::length(ex - cand) < 13.0f) { farEnough = false; break; }
                }
                if (farEnough && CheckPlacement(cand, -1) == PlacementStatus::Valid) {
                    tacticalPadsXZ_.push_back(cand);
                    if (tacticalPadsXZ_.size() >= 10u) return;
                }
            }
        }
    }
}

void HelioclastSim::GenerateAIArena(uint32_t seed, bool sandboxMode) {
    Initialize(0, sandboxMode);
    auto gen = GenerateAIEvolvedArena(seed);
    isAIArena_ = true;
    aiArenaSeed_ = seed;
    arenaFitness_ = gen.fitnessScore;
    arenaTitle_ = gen.arenaTitle;
    lanes_ = std::move(gen.lanes);
    arenaPillarsXZ_ = std::move(gen.pillarPositionsXZ);

    constructs_.clear();
    nextConstructId_ = 1;
    SetSunAngleDeg(gen.sunAngleDeg);
    PlaceStarterRig();
    BuildTacticalPads();
    SolveOptics();

    char buf[128];
    std::snprintf(buf, sizeof(buf), "Evolved '%s' (AI Fitness %d/100)! Drag mirrors & press START WAVE 1!",
                  arenaTitle_.c_str(), arenaFitness_);
    SetLux(buf, 3);
}

void HelioclastSim::BuildArenaLayout(int arenaIdx) {
    lanes_.clear();
    emitters_.clear();

    if (arenaIdx == 0) {
        // Solar Observatory (82m): Dual sweeping S-curves leaving (20,20), (24,-18), (-20,0) clean
        lanes_.push_back({{-74.0f, -6.0f}, {-56.0f, -38.0f}, {-24.0f, -46.0f}, {-4.0f, -26.0f}, {0.0f, 0.0f}});
        lanes_.push_back({{ 74.0f,  6.0f}, { 56.0f,  38.0f}, { 24.0f,  46.0f}, { 4.0f,  26.0f}, {0.0f, 0.0f}});
    } else if (arenaIdx == 1) {
        // Twin Eclipse Foundry (82m): Crossing figure-8 lanes
        lanes_.push_back({{-68.0f, -28.0f}, {-42.0f, -12.0f}, {-8.0f, -34.0f}, {22.0f, -18.0f}, {0.0f, 0.0f}});
        lanes_.push_back({{-68.0f,  28.0f}, {-42.0f,  12.0f}, {-8.0f,  34.0f}, {22.0f,  18.0f}, {0.0f, 0.0f}});
    } else {
        // Shattered Prism Citadel (82m): 3 converging lanes
        lanes_.push_back({{  0.0f, -74.0f}, {-14.0f, -44.0f}, { 6.0f, -24.0f}, {0.0f, 0.0f}});
        lanes_.push_back({{-66.0f,  38.0f}, {-38.0f,  28.0f}, {-18.0f,  14.0f}, {0.0f, 0.0f}});
        lanes_.push_back({{ 66.0f,  38.0f}, { 38.0f,  28.0f}, { 18.0f,  14.0f}, {0.0f, 0.0f}});
    }

    SetSunAngleDeg(sunAngleDeg_);
    PlaceStarterRig();
    BuildTacticalPads();
}

void HelioclastSim::SetSunAngleDeg(float deg) {
    sunAngleDeg_ = deg;
    float a = deg * (kPi / 180.0f);
    glm::vec2 dir1(std::cos(a), std::sin(a));
    glm::vec2 dir2(-std::sin(a), std::cos(a));

    emitters_.clear();
    emitters_.push_back(SolarEmitter{-dir1 * (kArenaRadius - 3.0f), dir1, SpecWhite, 22.0f, 0.95f});
    emitters_.push_back(SolarEmitter{-dir2 * (kArenaRadius - 3.0f), dir2, SpecWhite, 18.0f, 0.85f});
    if (arenaIdx_ == 2 || lanes_.size() >= 3) {
        glm::vec2 dir3 = glm::normalize(glm::vec2(-dir1.x * 0.6f + dir2.x * 0.8f, -dir1.y * 0.6f + dir2.y * 0.8f));
        emitters_.push_back(SolarEmitter{-dir3 * (kArenaRadius - 3.0f), dir3, SpecWhite, 18.0f, 0.85f});
    }
    SolveOptics();
}

void HelioclastSim::UpdateOverclockAuras() {
    for (auto& c : constructs_) c.auraPowerMult = 1.0f;
    for (const auto& col : constructs_) {
        if (col.kind == ConstructKind::PhotoCollector && col.pathTier[1] >= 1) {
            float bonus = 0.20f * static_cast<float>(col.pathTier[1]);
            for (auto& target : constructs_) {
                if (target.id == col.id) continue;
                if (glm::length(target.posXZ - col.posXZ) <= 18.5f) {
                    target.auraPowerMult += bonus;
                }
            }
        }
    }
}

void HelioclastSim::ApplyStoryLoadout(int bonusLumens, float bonusMaxHp, float wattageMult, float flareDurMult, float cdMult) {
    // Multiplicative composition so mid-run cutscene decisions stack with starting Hangar loadout perks instead of wiping them!
    loadoutWattageMult_ = std::clamp(loadoutWattageMult_ * wattageMult, 0.8f, 2.2f);
    loadoutFlareDurMult_ = std::clamp(loadoutFlareDurMult_ * flareDurMult, 0.8f, 2.2f);
    loadoutCdMult_ = std::clamp(loadoutCdMult_ * cdMult, 0.45f, 1.2f);
    if (!sandboxMode_ && bonusLumens > 0) {
        lumens_ += bonusLumens;
    }
    if (bonusMaxHp > 0.5f) {
        heartMaxHp_ += bonusMaxHp;
        heartHp_ += bonusMaxHp;
    }
    SolveOptics();
}

void HelioclastSim::SolveOptics() {
    UpdateOverclockAuras();
    solver_.Solve(emitters_, constructs_, kArenaRadius, beams_, reactions_);
    float capMult = (1.0f + 0.18f * static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::SolarCapacitor)])) * loadoutWattageMult_;
    float flareMult = (solarFlareTimer_ > 0.0f) ? 2.4f : 1.0f;
    if (std::abs(capMult - 1.0f) > 1e-3f || flareMult > 1.01f) {
        for (auto& b : beams_) {
            b.power *= capMult * flareMult;
            if (flareMult > 1.01f) b.width = std::min(b.width * 1.45f, 3.2f);
        }
        for (auto& r : reactions_) {
            r.power *= capMult * (flareMult > 1.01f ? 2.2f : 1.0f);
        }
        for (auto& c : constructs_) {
            c.incomingPower *= capMult * flareMult;
        }
    }
    threatGrid_.Rebuild(beams_, reactions_, kArenaRadius);
    commander_.Analyze(beams_, heartHp_ / std::max(heartMaxHp_, 1.0f));
}

void HelioclastSim::OpenRelicDraft() {
    relicDraftOpen_ = true;
    int pool[6] = {0, 1, 2, 3, 4, 5};
    uint32_t rng = static_cast<uint32_t>(wave_ * 2654435761u ^ (TotalRelics() + 1) * 2246822519u ^ (highScore_ + 17u));
    for (int i = 5; i > 0; --i) {
        rng = rng * 1664525u + 1013904223u;
        int j = static_cast<int>((rng >> 16) % static_cast<uint32_t>(i + 1));
        std::swap(pool[i], pool[j]);
    }
    for (int i = 0; i < 3; ++i) {
        draftChoices_[i] = static_cast<RelicKind>(pool[i]);
    }
    SetLux("Milestone Wave Cleared! Pick 1 of 3 Optical Relics to empower your prism network!", 3);
}

bool HelioclastSim::PickRelic(int choiceIdx) {
    if (!relicDraftOpen_ || choiceIdx < 0 || choiceIdx >= 3) return false;
    RelicKind chosen = draftChoices_[choiceIdx];
    ++relicStacks_[static_cast<size_t>(chosen)];
    relicDraftOpen_ = false;
    if (chosen == RelicKind::HeartAegis) {
        heartMaxHp_ += 25.0f;
        heartHp_ = std::min(heartMaxHp_, heartHp_ + 25.0f);
    }
    PushCallout({0.0f, 5.5f, 0.0f}, std::string("RELIC: ") + RelicName(chosen), {0.35f, 0.95f, 1.0f}, 1.8f);
    SetLux(std::string("Equipped ") + RelicName(chosen) + "! " + RelicDesc(chosen), 0);
    SolveOptics();
    return true;
}

const char* HelioclastSim::PlacementStatusText(PlacementStatus s) noexcept {
    switch (s) {
        case PlacementStatus::Valid:                return "VALID BUILD SPOT";
        case PlacementStatus::TooCloseToHeart:      return "BLOCKED: TOO CLOSE TO HEART";
        case PlacementStatus::OutOfBounds:          return "BLOCKED: OUTSIDE OBSERVATORY";
        case PlacementStatus::OnEnemyPath:          return "BLOCKED: ON ENEMY LANE";
        case PlacementStatus::OnSpawnPortal:        return "BLOCKED: ON SPAWN PORTAL";
        case PlacementStatus::OnEmitter:            return "BLOCKED: ON SOLAR EMITTER";
        case PlacementStatus::OnPillar:             return "BLOCKED: ON MONOLITH";
        case PlacementStatus::OverlappingConstruct: return "BLOCKED: TOO CLOSE TO TOWER";
        default:                                    return "BLOCKED";
    }
}

PlacementStatus HelioclastSim::CheckPlacement(glm::vec2 posXZ, int ignoreConstructId) const noexcept {
    float r = glm::length(posXZ);
    if (r < 11.5f) return PlacementStatus::TooCloseToHeart;
    for (const auto& lane : lanes_) {
        if (!lane.empty() && glm::length(posXZ - lane[0]) < 10.0f) {
            return PlacementStatus::OnSpawnPortal;
        }
    }
    if (r > kArenaRadius - 6.0f) return PlacementStatus::OutOfBounds;

    glm::vec2 dummy(0.0f);
    for (const auto& lane : lanes_) {
        for (size_t wi = 0; wi + 1 < lane.size(); ++wi) {
            if (DistPointToSegment2D(posXZ, lane[wi], lane[wi + 1], dummy) < 6.5f) {
                return PlacementStatus::OnEnemyPath;
            }
        }
    }
    for (const auto& em : emitters_) {
        if (glm::length(posXZ - em.posXZ) < 7.5f) return PlacementStatus::OnEmitter;
    }
    for (const auto& pil : arenaPillarsXZ_) {
        if (glm::length(posXZ - pil) < 6.8f) return PlacementStatus::OnPillar;
    }
    for (const auto& c : constructs_) {
        if (c.id == ignoreConstructId) continue;
        if (glm::length(c.posXZ - posXZ) < 6.2f) return PlacementStatus::OverlappingConstruct;
    }
    return PlacementStatus::Valid;
}

bool HelioclastSim::CanPlaceAt(glm::vec2 posXZ, int ignoreConstructId) const noexcept {
    return CheckPlacement(posXZ, ignoreConstructId) == PlacementStatus::Valid;
}

int HelioclastSim::PlaceConstruct(ConstructKind kind, glm::vec2 posXZ, float yawRad) {
    if (!CanPlaceAt(posXZ, -1)) return -1;
    int cost = ConstructCost(kind);
    if (!sandboxMode_ && lumens_ < cost) return -1;
    if (!sandboxMode_) lumens_ -= cost;

    OpticalConstruct nc;
    nc.id = nextConstructId_++;
    nc.kind = kind;
    nc.posXZ = posXZ;
    nc.yawRad = yawRad;
    constructs_.push_back(nc);
    selectedConstructId_ = nc.id;
    onboarding_.placedConstruct = true;
    if (onboarding_.movedOrRotated && onboarding_.placedConstruct && onboarding_.startedWave) {
        onboarding_.completed = true;
    }
    SolveOptics();
    return nc.id;
}

bool HelioclastSim::MoveConstruct(int id, glm::vec2 newPosXZ) {
    if (!CanPlaceAt(newPosXZ, id)) return false;
    if (auto* c = FindConstructMutable(id)) {
        c->posXZ = newPosXZ;
        onboarding_.movedOrRotated = true;
        if (onboarding_.movedOrRotated && onboarding_.placedConstruct && onboarding_.startedWave) {
            onboarding_.completed = true;
        }
        SolveOptics();
        return true;
    }
    return false;
}

bool HelioclastSim::RotateConstruct(int id, float deltaRad) {
    if (auto* c = FindConstructMutable(id)) {
        c->yawRad += deltaRad;
        while (c->yawRad > kPi) c->yawRad -= 2.0f * kPi;
        while (c->yawRad < -kPi) c->yawRad += 2.0f * kPi;
        onboarding_.movedOrRotated = true;
        if (onboarding_.movedOrRotated && onboarding_.placedConstruct && onboarding_.startedWave) {
            onboarding_.completed = true;
        }
        SolveOptics();
        return true;
    }
    return false;
}

bool HelioclastSim::SetConstructYaw(int id, float yawRad) {
    if (auto* c = FindConstructMutable(id)) {
        while (yawRad > kPi) yawRad -= 2.0f * kPi;
        while (yawRad < -kPi) yawRad += 2.0f * kPi;
        c->yawRad = yawRad;
        onboarding_.movedOrRotated = true;
        if (onboarding_.movedOrRotated && onboarding_.placedConstruct && onboarding_.startedWave) {
            onboarding_.completed = true;
        }
        SolveOptics();
        return true;
    }
    return false;
}

bool HelioclastSim::SetConstructTargetMode(int id, TargetPriority mode) {
    if (auto* c = FindConstructMutable(id)) {
        c->targetMode = mode;
        return true;
    }
    return false;
}

void HelioclastSim::PreviewPlacementOptics(ConstructKind kind, glm::vec2 posXZ, float yawRad, std::vector<BeamSegment>& outBeams) const {
    auto tmpConstructs = constructs_;
    OpticalConstruct ghost;
    ghost.id = 999999;
    ghost.kind = kind;
    ghost.posXZ = posXZ;
    ghost.yawRad = yawRad;
    tmpConstructs.push_back(ghost);
    std::vector<BeamReaction> dummyRx;
    solver_.Solve(emitters_, tmpConstructs, kArenaRadius, outBeams, dummyRx);
}

int HelioclastSim::SellRefund(int id) const noexcept {
    const auto* c = FindConstruct(id);
    if (!c) return 0;
    int totalInvested = ConstructCost(c->kind);
    for (int p = 0; p < 3; ++p) {
        for (int t = 1; t <= c->pathTier[p]; ++t) {
            totalInvested += UpgradeCost(c->kind, p, t);
        }
    }
    return (totalInvested * 3) / 4;
}

bool HelioclastSim::SellConstruct(int id) {
    for (size_t i = 0; i < constructs_.size(); ++i) {
        if (constructs_[i].id == id) {
            int refund = SellRefund(id);
            if (!sandboxMode_) lumens_ += refund;
            constructs_.erase(constructs_.begin() + static_cast<ptrdiff_t>(i));
            if (selectedConstructId_ == id) selectedConstructId_ = -1;
            SolveOptics();
            return true;
        }
    }
    return false;
}

int HelioclastSim::UpgradeCost(ConstructKind kind, int /*path*/, int nextTier) const noexcept {
    int base = ConstructCost(kind);
    static constexpr float kMult[6] = {1.0f, 0.75f, 1.25f, 2.0f, 3.4f, 6.0f};
    int t = std::clamp(nextTier, 1, 5);
    return static_cast<int>(static_cast<float>(base) * kMult[t]);
}

bool HelioclastSim::CanUpgrade(int id, int path) const noexcept {
    if (path < 0 || path >= 3) return false;
    const auto* c = FindConstruct(id);
    if (!c) return false;
    int cur = c->pathTier[path];
    if (cur >= 5) return false;

    int activePaths = 0;
    bool anotherOver2 = false;
    for (int p = 0; p < 3; ++p) {
        if (c->pathTier[p] > 0) ++activePaths;
        if (p != path && c->pathTier[p] > 2) anotherOver2 = true;
    }
    if (cur == 0 && activePaths >= 2) return false;
    if (cur + 1 > 2 && anotherOver2) return false;
    return true;
}

bool HelioclastSim::UpgradeConstruct(int id, int path) {
    if (!CanUpgrade(id, path)) return false;
    auto* c = FindConstructMutable(id);
    if (!c) return false;
    int nextT = c->pathTier[path] + 1;
    int cost = UpgradeCost(c->kind, path, nextT);
    if (!sandboxMode_ && lumens_ < cost) return false;
    if (!sandboxMode_) lumens_ -= cost;
    c->pathTier[path] = nextT;
    c->hitFlash = 1.0f;
    PushCallout(glm::vec3(c->posXZ.x, 4.2f, c->posXZ.y),
                UpgradeTierName(c->kind, path, nextT),
                glm::vec3(1.0f, 0.85f, 0.35f), 1.35f);
    SolveOptics();
    return true;
}

const OpticalConstruct* HelioclastSim::FindConstruct(int id) const noexcept {
    for (const auto& c : constructs_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

OpticalConstruct* HelioclastSim::FindConstructMutable(int id) noexcept {
    for (auto& c : constructs_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

int HelioclastSim::PickConstructAt(glm::vec2 posXZ, float maxDist) const noexcept {
    int bestId = -1;
    float bestD = maxDist;
    for (const auto& c : constructs_) {
        float d = glm::length(c.posXZ - posXZ);
        if (d < bestD) {
            bestD = d;
            bestId = c.id;
        }
    }
    return bestId;
}

bool HelioclastSim::ComputeAimHandlePosXZ(const OpticalConstruct& c, glm::vec2& outPosXZ) const noexcept {
    if (c.kind == ConstructKind::PhotoCollector || c.kind == ConstructKind::ApexSingularity) {
        return false;
    }
    glm::vec2 dir(std::cos(c.yawRad), std::sin(c.yawRad));
    if (c.kind == ConstructKind::HeliostatMirror) {
        float bestPow = -1.0f;
        for (const auto& b : beams_) {
            if (b.sourceConstructId == c.id && b.power > bestPow) {
                glm::vec2 d = b.endXZ - b.startXZ;
                float len = glm::length(d);
                if (len > 0.1f) {
                    bestPow = b.power;
                    dir = d / len;
                }
            }
        }
    }
    outPosXZ = c.posXZ + dir * 7.5f;
    return true;
}

void HelioclastSim::ContinueEndless() {
    if (mode_ != HelioMode::Victory) return;
    endlessMode_ = true;
    mode_ = HelioMode::Playing;
    ++wave_;
    bestWaveReached_ = std::max(bestWaveReached_, wave_);
    waveCountdown_ = 10.0f;
    OpenRelicDraft();
}

const AnomalyEnemy* HelioclastSim::ActiveBoss() const noexcept {
    for (const auto& e : enemies_) {
        if (e.kind == AnomalyKind::EclipseSovereign) return &e;
    }
    return nullptr;
}

std::string HelioclastSim::NextWavePreviewText() const {
    int w = wave_;
    int count = 7 + w * 3;
    char buf[128];
    if (w % 5 == 0) {
        std::snprintf(buf, sizeof(buf), "Wave %d BOSS: Eclipse Sovereign + %d Escorts", w, count);
    } else if (w >= 4) {
        std::snprintf(buf, sizeof(buf), "Wave %d: %d Foes (Basalt [RED], Wraith [BLUE], Hydra [GREEN])", w, count);
    } else if (w >= 2) {
        std::snprintf(buf, sizeof(buf), "Wave %d: %d Foes (Shards, Sprinters, Basalt Hulk [RED])", w, count);
    } else {
        std::snprintf(buf, sizeof(buf), "Wave %d: %d Obsidian Shards & Chrome Sprinters", w, count);
    }
    return std::string(buf);
}

void HelioclastSim::SpawnWaveQueue(int waveNum) {
    spawnQueue_.clear();
    commander_.Analyze(beams_, heartHp_ / std::max(heartMaxHp_, 1.0f));
    const auto& cmd = commander_.Telemetry();

    int count = 7 + waveNum * 3;
    int maxCounters = (waveNum >= 3) ? std::max(1, (count * cmd.counterPct) / 100) : 0;
    int spawnedCounters = 0;

    AnomalyKind counterKind = AnomalyKind::ObsidianShard;
    if (commander_.DominantSpectrum() == SpecRed) counterKind = AnomalyKind::PhaseWraith;
    else if (commander_.DominantSpectrum() == SpecBlue) counterKind = AnomalyKind::BasaltHulk;
    else if (commander_.DominantSpectrum() == SpecGreen) counterKind = AnomalyKind::UmbraStalker;

    for (int i = 0; i < count; ++i) {
        if (spawnedCounters < maxCounters && (i % 3 == 2)) {
            spawnQueue_.push_back(counterKind);
            ++spawnedCounters;
        } else if (waveNum >= 2 && i % 5 == 2) spawnQueue_.push_back(AnomalyKind::BasaltHulk);
        else if (waveNum >= 3 && i % 5 == 3) spawnQueue_.push_back(AnomalyKind::PhaseWraith);
        else if (waveNum >= 4 && i % 6 == 4) spawnQueue_.push_back(AnomalyKind::HydraCluster);
        else if (waveNum >= 6 && i % 7 == 5) spawnQueue_.push_back(AnomalyKind::UmbraStalker);
        else if (i % 3 == 1) spawnQueue_.push_back(AnomalyKind::ChromeSprinter);
        else spawnQueue_.push_back(AnomalyKind::ObsidianShard);
    }
    if (waveNum % 5 == 0) {
        spawnQueue_.push_back(AnomalyKind::EclipseSovereign);
        SetLux("Eclipse Sovereign incoming! Match your beam color to its shifting shield!", 2);
    } else if (cmd.mercyActive) {
        SetLux("Solar Heart low! AI Commander eased counter-shields & boosted Lumen bounties (+15%)!", 1);
    } else if (waveNum >= 3) {
        SetLux("AI Commander: " + cmd.counterReason + " (Press [B] to view A* paths!)", 1);
    }
    waveActive_ = true;
    waitingForFirstWave_ = false;
    onboarding_.startedWave = true;
    if (onboarding_.movedOrRotated && onboarding_.placedConstruct && onboarding_.startedWave) {
        onboarding_.completed = true;
    }
    spawnTimer_ = 0.25f;
}

void HelioclastSim::SpawnEnemy(AnomalyKind kind, int laneIdx, float hpScale) {
    if (lanes_.empty()) return;
    int li = laneIdx % static_cast<int>(lanes_.size());
    AnomalyEnemy e;
    e.id = nextEnemyId_++;
    e.kind = kind;
    e.laneIdx = li;
    e.posXZ = lanes_[li][0];
    e.waypointIdx = 1;
    e.speed = 7.2f;
    e.radius = 1.9f;
    e.hp = 95.0f * hpScale;

    if (kind == AnomalyKind::BasaltHulk) {
        e.hp = 245.0f * hpScale;
        e.speed = 4.8f;
        e.radius = 2.5f;
    } else if (kind == AnomalyKind::PhaseWraith) {
        e.hp = 175.0f * hpScale;
        e.speed = 7.6f;
        e.radius = 2.1f;
    } else if (kind == AnomalyKind::HydraCluster) {
        e.hp = 210.0f * hpScale;
        e.speed = 6.0f;
        e.radius = 2.2f;
    } else if (kind == AnomalyKind::UmbraStalker) {
        e.hp = 195.0f * hpScale;
        e.speed = 8.2f;
        e.radius = 2.0f;
    } else if (kind == AnomalyKind::ChromeSprinter) {
        e.hp = 72.0f * hpScale;
        e.speed = 11.4f;
        e.radius = 1.6f;
    } else if (kind == AnomalyKind::EclipseSovereign) {
        e.hp = (1450.0f + static_cast<float>(wave_) * 240.0f) * hpScale;
        e.speed = 3.2f;
        e.radius = 4.2f;
        e.bossWeakness = SpecBlue;
    }
    e.maxHp = e.hp;
    float avoidW = (kind == AnomalyKind::ObsidianShard || kind == AnomalyKind::BasaltHulk) ? 0.15f : 0.75f;
    e.aiPathXZ = threatGrid_.FindCorridorPathAStar(e.posXZ, lanes_[li], avoidW, 2.4f);
    e.aiWaypointIdx = 0;
    e.aiPathTimer = 0.45f;
    enemies_.push_back(e);
}

bool HelioclastSim::StartNextWave() {
    if (mode_ != HelioMode::Playing || relicDraftOpen_) return false;
    if (sandboxMode_) {
        if (waveActive_) ++wave_;
        std::vector<AnomalyKind> prevQueue = std::move(spawnQueue_);
        SpawnWaveQueue(wave_);
        if (!prevQueue.empty()) {
            prevQueue.insert(prevQueue.end(), spawnQueue_.begin(), spawnQueue_.end());
            spawnQueue_ = std::move(prevQueue);
        }
        return true;
    }
    if (!waveActive_) {
        if (!waitingForFirstWave_ && waveCountdown_ > 0.5f) {
            lumens_ += 50;
            PushCallout({0.0f, 5.0f, 0.0f}, "+50L EARLY WAVE", {1.0f, 0.85f, 0.25f}, 1.3f);
        }
        SpawnWaveQueue(wave_);
        return true;
    }
    return false;
}

void HelioclastSim::SpawnBossNow() {
    if (relicDraftOpen_) return;
    SpawnEnemy(AnomalyKind::EclipseSovereign, 0, 1.0f + static_cast<float>(wave_) * 0.12f);
    waveActive_ = true;
    waitingForFirstWave_ = false;
    onboarding_.startedWave = true;
}

void HelioclastSim::SpawnShowcaseBossRig() {
    Initialize(2, true); // Shattered Prism Citadel in Sandbox
    isBossShowcase_ = true;
    ClearArenaConstructs(); // Prevent starter prism collision with showcase Pentaprism!
    waitingForFirstWave_ = false;
    onboarding_.completed = true;
    // Place showcase Pentaprism squarely on Emitter 0's white beam, plus Condenser, Amp & Hex-Quasar Singularity!
    glm::vec2 pPos = FindNearestLegalSpot({-22.0f, -12.0f});
    if (!emitters_.empty()) {
        const auto& em = emitters_[0];
        static constexpr float kDists[6] = {54.0f, 44.0f, 64.0f, 36.0f, 72.0f, 28.0f};
        for (float d : kDists) {
            glm::vec2 cand = em.posXZ + em.dirXZ * d;
            if (CanPlaceAt(cand, -1)) { pPos = cand; break; }
        }
    }
    int pId = PlaceConstruct(ConstructKind::DispersionPrism, pPos, 0.35f);
    if (pId >= 0) {
        UpgradeConstruct(pId, 2);
        UpgradeConstruct(pId, 2);
        UpgradeConstruct(pId, 2); // Pentaprism!
    }
    int sId = PlaceConstruct(ConstructKind::ApexSingularity, FindNearestLegalSpot({0.0f, 30.0f}), 0.2f);
    if (sId >= 0) {
        UpgradeConstruct(sId, 2);
        UpgradeConstruct(sId, 2);
        UpgradeConstruct(sId, 2); // Hex-Quasar!
    }
    PlaceConstruct(ConstructKind::FresnelCondenser, FindNearestLegalSpot({24.0f, -18.0f}), -2.4f);
    PlaceConstruct(ConstructKind::DiffractionAmp, FindNearestLegalSpot({-24.0f, 28.0f}), -0.7f);
    callouts_.clear();
    wave_ = 5;
    SpawnWaveQueue(5);
    // Bring Eclipse Sovereign to the front of the showcase queue so the Dreadnought enters immediately (not 13.6s late!)
    for (size_t qi = 0; qi < spawnQueue_.size(); ++qi) {
        if (spawnQueue_[qi] == AnomalyKind::EclipseSovereign) {
            auto bossSpawn = spawnQueue_[qi];
            spawnQueue_.erase(spawnQueue_.begin() + static_cast<ptrdiff_t>(qi));
            spawnQueue_.insert(spawnQueue_.begin(), bossSpawn);
            break;
        }
    }
}

void HelioclastSim::ClearArenaConstructs() {
    constructs_.clear();
    selectedConstructId_ = -1;
    SolveOptics();
}

bool HelioclastSim::TriggerSolarFlare() {
    if (solarFlareCooldown_ > 0.05f || mode_ != HelioMode::Playing || relicDraftOpen_) return false;
    float cdScale = std::max(0.35f, std::pow(0.75f, static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::AutoServoOverclock)])) * loadoutCdMult_);
    solarFlareTimer_ = 6.0f * loadoutFlareDurMult_;
    solarFlareCooldown_ = 22.0f * cdScale;
    PushCallout({0.0f, 5.5f, 0.0f}, "SOLAR FLARE x2.4!", {1.0f, 0.82f, 0.25f}, 1.5f);
    SolveOptics();
    return true;
}

bool HelioclastSim::TriggerChromaticNova() {
    if (novaCooldown_ > 0.05f || mode_ != HelioMode::Playing || relicDraftOpen_) return false;
    float cdScale = std::max(0.35f, std::pow(0.75f, static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::AutoServoOverclock)])) * loadoutCdMult_);
    novaCooldown_ = 26.0f * cdScale;
    for (auto& e : enemies_) {
        e.hp -= 125.0f;
        e.slowTimer = 3.0f;
        e.hitFlash = 1.0f;
    }
    PushCallout({0.0f, 5.5f, 0.0f}, "CHROMATIC NOVA!", {0.85f, 0.35f, 1.0f}, 1.5f);
    return true;
}

bool HelioclastSim::TriggerOrbitalStrike(glm::vec2 targetXZ) {
    if (orbitalCooldown_ > 0.05f || mode_ != HelioMode::Playing || relicDraftOpen_) return false;
    float cdScale = std::max(0.35f, std::pow(0.75f, static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::AutoServoOverclock)])) * loadoutCdMult_);
    float r = glm::length(targetXZ);
    if (r > kArenaRadius) {
        targetXZ = (targetXZ / r) * (kArenaRadius - 2.0f);
    }
    orbitalCooldown_ = 20.0f * cdScale;
    orbitalStrikeTimer_ = 1.15f;
    orbitalStrikePosXZ_ = targetXZ;
    for (auto& e : enemies_) {
        if (glm::length(e.posXZ - targetXZ) <= 14.5f) {
            e.hp -= 240.0f;
            e.slowTimer = std::max(e.slowTimer, 2.5f);
            e.meltTimer = std::max(e.meltTimer, 4.0f);
            e.hitFlash = 1.0f;
        }
    }
    PushCallout({targetXZ.x, 4.5f, targetXZ.y}, "ORBITAL STRIKE!", {1.0f, 0.90f, 0.30f}, 1.4f);
    return true;
}

void HelioclastSim::TogglePause() noexcept {
    if (mode_ == HelioMode::Playing) mode_ = HelioMode::Paused;
    else if (mode_ == HelioMode::Paused) mode_ = HelioMode::Playing;
}

HelioTickOutput HelioclastSim::StepTick(float dt, int manualAimConstructId, bool freezeCombat) {
    HelioTickOutput out;
    if (mode_ != HelioMode::Playing || relicDraftOpen_) return out;

    // Step floating combat callouts
    for (size_t i = 0; i < callouts_.size();) {
        callouts_[i].age += dt;
        callouts_[i].pos.y += dt * 3.4f;
        if (callouts_[i].age >= callouts_[i].life) {
            callouts_.erase(callouts_.begin() + static_cast<ptrdiff_t>(i));
        } else {
            ++i;
        }
    }

    if (freezeCombat) {
        // Keep optical deck visibly alive (Apex Singularity spin + ambient laser sparkles) while freezing enemy advance & Solar Heart damage!
        bool needSpin = false;
        for (auto& c : constructs_) {
            if (c.kind == ConstructKind::ApexSingularity) {
                c.yawRad += dt * (0.75f + static_cast<float>(c.pathTier[2]) * 0.30f);
                while (c.yawRad > kPi) c.yawRad -= 2.0f * kPi;
                needSpin = true;
            }
        }
        if (needSpin) SolveOptics();
        beamParticleTimer_ += dt;
        if (beamParticleTimer_ >= 0.14f && !beams_.empty()) {
            beamParticleTimer_ = 0.0f;
            const auto& b = beams_[static_cast<size_t>(nextEnemyId_ + thermalShocksTotal_) % beams_.size()];
            glm::vec2 mid = 0.5f * (b.startXZ + b.endXZ);
            out.particles.push_back(HelioParticleEvent{
                {mid.x, 1.5f, mid.y}, {0.0f, 3.2f, 0.0f},
                SpectrumToColor(b.spectrum) * 1.8f, 0.55f, 0.50f, 0});
        }
        return out;
    }

    if (bossDisruptCooldown_ > 0.0f) {
        bossDisruptCooldown_ = std::max(0.0f, bossDisruptCooldown_ - dt);
    }

    if (comboTimer_ > 0.0f) {
        comboTimer_ = std::max(0.0f, comboTimer_ - dt);
        if (comboTimer_ <= 0.0f) comboCount_ = 0;
    }

    if (solarFlareTimer_ > 0.0f) {
        solarFlareTimer_ = std::max(0.0f, solarFlareTimer_ - dt);
        if (solarFlareTimer_ <= 0.0f) SolveOptics();
    }
    if (solarFlareCooldown_ > 0.0f) solarFlareCooldown_ = std::max(0.0f, solarFlareCooldown_ - dt);
    if (novaCooldown_ > 0.0f) novaCooldown_ = std::max(0.0f, novaCooldown_ - dt);
    if (orbitalCooldown_ > 0.0f) orbitalCooldown_ = std::max(0.0f, orbitalCooldown_ - dt);
    if (orbitalStrikeTimer_ > 0.0f) orbitalStrikeTimer_ = std::max(0.0f, orbitalStrikeTimer_ - dt);
    if (reactionAudioCooldown_ > 0.0f) reactionAudioCooldown_ = std::max(0.0f, reactionAudioCooldown_ - dt);

    // Construct updates: Apex spin, Path-B Auto-Tracking Mirror servos, Path-B/A periodic abilities
    bool needOpticsResolve = false;
    for (auto& c : constructs_) {
        if (c.hitFlash > 0.0f) c.hitFlash = std::max(0.0f, c.hitFlash - dt * 3.0f);

        if (c.kind == ConstructKind::ApexSingularity) {
            c.yawRad += dt * (0.95f + static_cast<float>(c.pathTier[2]) * 0.40f);
            while (c.yawRad > kPi) c.yawRad -= 2.0f * kPi;
            needOpticsResolve = true;
        }

        // Path-B Heliostat Mirror Auto-Tracking Servo (yields while player manually drags Aim Orb!)
        if (c.kind == ConstructKind::HeliostatMirror && c.pathTier[1] >= 1 && c.incomingPower > 0.1f
            && !enemies_.empty() && c.id != manualAimConstructId) {
            const AnomalyEnemy* target = nullptr;
            float bestScore = -1e9f;
            for (const auto& e : enemies_) {
                float d = glm::length(e.posXZ - c.posXZ);
                if (d > 78.0f) continue;
                float score = -d;
                if (c.targetMode == TargetPriority::Strong) score = e.hp;
                else if (c.targetMode == TargetPriority::Boss) score = (e.kind == AnomalyKind::EclipseSovereign) ? 1e6f : e.hp;
                else score = -glm::length(e.posXZ); // First = closest to Solar Heart!
                if (score > bestScore) {
                    bestScore = score;
                    target = &e;
                }
            }
            if (target && glm::length(target->posXZ - c.posXZ) > 0.2f) {
                glm::vec2 toE = glm::normalize(target->posXZ - c.posXZ);
                glm::vec2 inDir(0.0f, 1.0f);
                float bestPow = -1.0f;
                for (const auto& b : beams_) {
                    if (b.hitConstructId == c.id) {
                        glm::vec2 d = b.endXZ - b.startXZ;
                        float len = glm::length(d);
                        if (len > 0.05f && b.power > bestPow) {
                            bestPow = b.power;
                            inDir = d / len;
                        }
                    }
                }
                if (bestPow > 0.0f) {
                    glm::vec2 bisector = toE - inDir;
                    if (glm::length(bisector) <= 0.06f) {
                        bisector = glm::vec2(-inDir.y, inDir.x); // Grazing straight-through fallback
                    }
                    float desiredYaw = std::atan2(bisector.y, bisector.x);
                    // Mirrors are double-sided (n == -n), wrap error into [-PI/2, PI/2] to avoid 180-deg swings!
                    float diff = WrapAngleDiff(desiredYaw, c.yawRad);
                    while (diff > kPi * 0.5f) diff -= kPi;
                    while (diff < -kPi * 0.5f) diff += kPi;
                    float maxStep = dt * (1.4f + static_cast<float>(c.pathTier[1]) * 0.8f);
                    c.yawRad += std::clamp(diff, -maxStep, maxStep);
                    while (c.yawRad > kPi) c.yawRad -= 2.0f * kPi;
                    while (c.yawRad < -kPi) c.yawRad += 2.0f * kPi;
                    needOpticsResolve = true;
                }
            }
        }

        // Periodic Active Tower Abilities (require incoming laser power > 0.1W!)
        if (c.incomingPower > 0.1f &&
            ((c.kind == ConstructKind::DispersionPrism && c.pathTier[1] >= 1) ||
             (c.kind == ConstructKind::FresnelCondenser && c.pathTier[1] >= 1) ||
             (c.kind == ConstructKind::DiffractionAmp && (c.pathTier[0] >= 1 || c.pathTier[1] >= 1)))) {
            c.abilityTimer += dt;
            float period = (c.kind == ConstructKind::FresnelCondenser) ? 2.4f : 1.6f;
            if (c.abilityTimer >= period && !enemies_.empty()) {
                bool firedAbility = false;
                if (c.kind == ConstructKind::DispersionPrism && c.pathTier[1] >= 1) {
                    float rad = 14.0f + static_cast<float>(c.pathTier[1]) * 2.5f;
                    float dmg = 18.0f * static_cast<float>(c.pathTier[1]);
                    bool hit = false;
                    for (auto& e : enemies_) {
                        if (glm::length(e.posXZ - c.posXZ) <= rad) {
                            e.hp -= dmg;
                            e.slowTimer = std::max(e.slowTimer, 1.2f);
                            e.hitFlash = 1.0f;
                            c.totalDamage += dmg;
                            hit = true;
                        }
                    }
                    if (hit) {
                        firedAbility = true;
                        out.particles.push_back(HelioParticleEvent{
                            {c.posXZ.x, 1.4f, c.posXZ.y}, {0, 0, 0}, {0.35f, 0.92f, 1.0f}, rad * 0.5f, 0.45f, 1});
                    }
                } else if (c.kind == ConstructKind::FresnelCondenser && c.pathTier[1] >= 1) {
                    AnomalyEnemy* strongest = nullptr;
                    constexpr float kMortarRange = 42.0f;
                    for (auto& e : enemies_) {
                        if (glm::length(e.posXZ - c.posXZ) <= kMortarRange) {
                            if (!strongest || e.hp > strongest->hp) strongest = &e;
                        }
                    }
                    if (strongest) {
                        firedAbility = true;
                        float dmg = 45.0f * static_cast<float>(c.pathTier[1]) * (strongest->meltTimer > 0.0f ? 1.85f : 1.0f);
                        strongest->hp -= dmg;
                        strongest->meltTimer = std::max(strongest->meltTimer, 2.5f);
                        strongest->hitFlash = 1.0f;
                        c.totalDamage += dmg;
                        out.particles.push_back(HelioParticleEvent{
                            {strongest->posXZ.x, 1.6f, strongest->posXZ.y}, {0, 0, 0}, {1.0f, 0.82f, 0.25f}, 6.0f, 0.5f, 1});
                    }
                } else if (c.kind == ConstructKind::DiffractionAmp) {
                    if (c.pathTier[0] >= 1) {
                        float dmg = 14.0f * static_cast<float>(c.pathTier[0]);
                        int arcs = 0;
                        for (auto& e : enemies_) {
                            if (glm::length(e.posXZ - c.posXZ) <= 22.0f && arcs < 2 + c.pathTier[0]) {
                                e.hp -= dmg;
                                e.hitFlash = 1.0f;
                                c.totalDamage += dmg;
                                out.particles.push_back(HelioParticleEvent{
                                    {e.posXZ.x, 1.6f, e.posXZ.y}, {0, 4.0f, 0}, {0.55f, 0.85f, 1.0f}, 1.2f, 0.35f, 0});
                                ++arcs;
                                firedAbility = true;
                            }
                        }
                    }
                    // Path B: Amplified Harmonic Pulse shockwave (applies Armor Melt + AoE pulse!)
                    if (c.pathTier[1] >= 1) {
                        float rad = 16.0f + static_cast<float>(c.pathTier[1]) * 3.0f;
                        float dmg = 16.0f * static_cast<float>(c.pathTier[1]);
                        bool hit = false;
                        for (auto& e : enemies_) {
                            if (glm::length(e.posXZ - c.posXZ) <= rad) {
                                e.hp -= dmg;
                                e.meltTimer = std::max(e.meltTimer, 2.5f + static_cast<float>(c.pathTier[1]) * 0.5f);
                                e.hitFlash = 1.0f;
                                c.totalDamage += dmg;
                                hit = true;
                            }
                        }
                        if (hit) {
                            firedAbility = true;
                            out.particles.push_back(HelioParticleEvent{
                                {c.posXZ.x, 1.4f, c.posXZ.y}, {0, 0, 0}, {1.0f, 0.65f, 0.22f}, rad * 0.55f, 0.50f, 1});
                        }
                    }
                }
                if (firedAbility) {
                    c.abilityTimer = 0.0f;
                } else {
                    c.abilityTimer = period;
                }
            }
        }
    }
    if (needOpticsResolve) SolveOptics();

    // Photovoltaic Collector income (+35% per Overdrive Conduit relic) — ONLY ticks during active waves!
    float colMult = 1.0f + 0.35f * static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::OverdriveConduit)]);
    float income = 4.0f;
    for (const auto& c : constructs_) {
        if (c.kind == ConstructKind::PhotoCollector && c.incomingPower > 0.5f) {
            income += c.incomingPower * (0.58f + static_cast<float>(c.pathTier[0]) * 0.28f) * colMult;
        }
    }
    lumensPerSec_ = waveActive_ ? income : 0.0f;
    if (!sandboxMode_ && waveActive_) {
        lumensAccum_ += income * dt;
        if (lumensAccum_ >= 1.0f) {
            int whole = static_cast<int>(lumensAccum_);
            lumens_ += whole;
            lumensAccum_ -= static_cast<float>(whole);
        }
    }

    // Auto-start wave countdown (pauses cleanly while Relic Draft modal is open)
    if (!waveActive_ && !sandboxMode_) {
        if (!relicDraftOpen_ && autoStartWaves_) {
            waveCountdown_ -= dt;
            if (waveCountdown_ <= 0.0f) {
                SpawnWaveQueue(wave_);
            }
        }
    } else if (waveActive_) {
        if (!spawnQueue_.empty()) {
            spawnTimer_ -= dt;
            if (spawnTimer_ <= 0.0f) {
                AnomalyKind k = spawnQueue_.front();
                spawnQueue_.erase(spawnQueue_.begin());
                int lane = static_cast<int>(spawnQueue_.size());
                float hpScale = 1.0f + static_cast<float>(wave_ - 1) * 0.22f;
                SpawnEnemy(k, lane, hpScale);
                spawnTimer_ = (k == AnomalyKind::EclipseSovereign) ? 1.4f : 0.62f;
            }
        } else if (enemies_.empty()) {
            if (sandboxMode_) {
                waveActive_ = false;
                ++wave_;
            } else {
            waveActive_ = false;
            out.waveCleared = true;
            int interestPct = 0;
            for (const auto& c : constructs_) {
                if (c.kind == ConstructKind::PhotoCollector) interestPct += c.pathTier[0] * 6;
            }
            int interest = (lumens_ * std::min(interestPct, 40)) / 100;
            int waveBonus = 75 + wave_ * 12 + interest;
            lumens_ += waveBonus;
            highScore_ += 200 + wave_ * 45;
            char wBuf[48];
            std::snprintf(wBuf, sizeof(wBuf), "WAVE %d CLEAR! +%dL", wave_, waveBonus);
            PushCallout({0.0f, 5.5f, 0.0f}, wBuf, {0.35f, 1.0f, 0.65f}, 1.8f);

            if (!endlessMode_ && wave_ >= kMaxCampaignWaves) {
                bestWaveReached_ = std::max(bestWaveReached_, wave_);
                mode_ = HelioMode::Victory;
                out.victory = true;
                SetLux("VICTORY! The Solar Heart blazes eternal across the prism sanctum!", 3);
                return out;
            }
            bestWaveReached_ = std::max(bestWaveReached_, wave_); // Record highest CLEARED wave!
            if (wave_ == 2 || wave_ == 4 || wave_ == 6 || wave_ == 8 || wave_ == 10 || wave_ == 14 || wave_ == 18
                || (endlessMode_ && wave_ >= 20 && (wave_ % 4 == 0))) {
                OpenRelicDraft();
            } else {
                SetLux("Wave cleared! Upgrade or drag your towers before launching the next wave!", 0);
            }
            ++wave_;
            waveCountdown_ = 8.0f;
            }
        }
    }

    // Elemental Cross-Beam Reactions: ONLY detonate & reset cooldown when an enemy is actually struck!
    reactionPulseTimer_ += dt;
    if (reactionPulseTimer_ >= 0.55f && !reactions_.empty() && !enemies_.empty()) {
        float rxMult = 1.0f + 0.35f * static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::CryoThermalLens)]);
        float extraSlow = 1.0f * static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::CryoThermalLens)]);
        bool anyReactionHit = false;
        int calloutsThisTick = 0;
        for (const auto& rx : reactions_) {
            bool hitAnyEnemy = false;
            float totalRxDmg = 0.0f;
            for (auto& e : enemies_) {
                if (glm::length(e.posXZ - rx.posXZ) < 9.5f) {
                    hitAnyEnemy = true;
                    float mult = ((e.meltTimer > 0.0f) ? 1.85f : 1.0f) * rxMult;
                    float dmg = 0.0f;
                    if (rx.kind == 0) { // Thermal-Shock (R+B)
                        dmg = rx.power * 1.65f * mult;
                        e.slowTimer = std::max(e.slowTimer, 1.6f + extraSlow);
                    } else if (rx.kind == 1) { // Harmonic Melt (R+G)
                        dmg = rx.power * 1.0f * mult;
                        e.meltTimer = std::max(e.meltTimer, 4.0f);
                    } else { // Cryo Shatter (G+B)
                        dmg = rx.power * 1.15f * mult;
                        e.slowTimer = std::max(e.slowTimer, 3.5f + extraSlow);
                    }
                    e.hp -= dmg;
                    totalRxDmg += dmg;
                    e.hitFlash = 1.0f;
                }
            }
            if (!hitAnyEnemy) continue;
            anyReactionHit = true;

            if (rx.sourceA >= 0) {
                if (auto* cA = FindConstructMutable(rx.sourceA)) cA->totalDamage += totalRxDmg * 0.5f;
            }
            if (rx.sourceB >= 0) {
                if (auto* cB = FindConstructMutable(rx.sourceB)) cB->totalDamage += totalRxDmg * 0.5f;
            }

            ++thermalShocksTotal_;
            highScore_ += 35;
            ++comboCount_;
            comboTimer_ = 4.0f;
            if (!sandboxMode_ && (comboCount_ % 3 == 0)) {
                lumens_ += 15;
            }
            if (thermalShocksTotal_ == 1) {
                if (rx.kind == 0) SetLux("BOOM! Thermal-Shock detonation! Crossing R+B beams melts waves!", 3);
                else if (rx.kind == 1) SetLux("HARMONIC MELT! Crossing R+G beams shreds enemy armor!", 3);
                else SetLux("CRYO SHATTER! Crossing B+G beams freezes and shatters foes!", 3);
            }

            if (reactionAudioCooldown_ <= 0.0f) {
                out.thermalShockTriggered = true;
                out.reactionTriggeredKind = rx.kind;
                reactionAudioCooldown_ = 1.15f;
            }
            out.trauma = std::max(out.trauma, (rx.kind == 0) ? 0.24f : 0.12f);

            const char* label = (rx.kind == 0) ? "THERMAL SHOCK!" : ((rx.kind == 1) ? "ARMOR MELT!" : "CRYO SHATTER!");
            glm::vec3 col = (rx.kind == 0) ? glm::vec3(1.0f, 0.35f, 0.92f)
                          : ((rx.kind == 1) ? glm::vec3(1.0f, 0.80f, 0.22f)
                                            : glm::vec3(0.32f, 0.96f, 1.0f));
            if (calloutsThisTick < 2) {
                PushCallout({rx.posXZ.x, 3.2f, rx.posXZ.y}, label, col, 1.1f);
                ++calloutsThisTick;
            }

            out.particles.push_back(HelioParticleEvent{
                {rx.posXZ.x, 1.3f, rx.posXZ.y}, {0.0f, 0.0f, 0.0f}, col, 7.5f, 0.55f, 1});
            for (int k = 0; k < 6; ++k) {
                float a = static_cast<float>(k) * 1.0472f + static_cast<float>(thermalShocksTotal_);
                out.particles.push_back(HelioParticleEvent{
                    {rx.posXZ.x, 1.4f, rx.posXZ.y},
                    {std::cos(a) * 14.0f, 7.0f, std::sin(a) * 14.0f},
                    col, 0.85f, 0.55f, 0});
            }
        }
        if (anyReactionHit) {
            reactionPulseTimer_ = 0.0f;
        }
    }

    // Subtle ambient beam sparkles
    beamParticleTimer_ += dt;
    if (beamParticleTimer_ >= 0.16f && !beams_.empty()) {
        beamParticleTimer_ = 0.0f;
        const auto& b = beams_[static_cast<size_t>(nextEnemyId_ + thermalShocksTotal_) % beams_.size()];
        glm::vec2 mid = 0.5f * (b.startXZ + b.endXZ);
        out.particles.push_back(HelioParticleEvent{
            {mid.x, 1.5f, mid.y}, {0.0f, 3.2f, 0.0f},
            SpectrumToColor(b.spectrum) * 1.8f, 0.55f, 0.50f, 0});
    }

    // Step Enemies + Apply Continuous Laser Beam Damage!
    for (size_t i = 0; i < enemies_.size();) {
        auto& e = enemies_[i];
        if (e.hitFlash > 0.0f) e.hitFlash = std::max(0.0f, e.hitFlash - dt * 4.0f);
        if (e.slowTimer > 0.0f) e.slowTimer = std::max(0.0f, e.slowTimer - dt);
        if (e.meltTimer > 0.0f) e.meltTimer = std::max(0.0f, e.meltTimer - dt);
        if (e.greenSuppressTimer > 0.0f) e.greenSuppressTimer = std::max(0.0f, e.greenSuppressTimer - dt);

        if (e.hp > 0.0f && e.kind == AnomalyKind::EclipseSovereign) {
            e.bossCycleTimer += dt;
            if (e.bossCycleTimer >= 6.0f) {
                e.bossCycleTimer = 0.0f;
                if (e.bossWeakness == SpecBlue) e.bossWeakness = SpecRed;
                else if (e.bossWeakness == SpecRed) e.bossWeakness = SpecGreen;
                else e.bossWeakness = SpecBlue;
                PushCallout({e.posXZ.x, 5.5f, e.posXZ.y},
                            std::string("SHIELD -> ") + SpectrumName(e.bossWeakness),
                            SpectrumToColor(e.bossWeakness), 1.4f);
            }
            float hpFrac = e.hp / std::max(e.maxHp, 1.0f);
            if (bossDisruptCooldown_ <= 0.0f
                && ((e.bossSkullsTriggered == 0 && hpFrac < 0.66f) || (e.bossSkullsTriggered == 1 && hpFrac < 0.33f))) {
                ++e.bossSkullsTriggered;
                bossDisruptCooldown_ = 1.8f;
                int disrupted = 0;
                // Prioritize Heliostat Mirrors, then fall back to any aimable Prism/Condenser/Amplifier!
                auto disruptPass = [&](bool mirrorsOnly) {
                    for (auto& c : constructs_) {
                        if (disrupted >= 2) break;
                        bool match = mirrorsOnly
                            ? (c.kind == ConstructKind::HeliostatMirror)
                            : (c.kind == ConstructKind::DispersionPrism || c.kind == ConstructKind::FresnelCondenser || c.kind == ConstructKind::DiffractionAmp);
                        if (match) {
                            c.yawRad += (disrupted % 2 == 0) ? 0.28f : -0.28f;
                            while (c.yawRad > kPi) c.yawRad -= 2.0f * kPi;
                            while (c.yawRad < -kPi) c.yawRad += 2.0f * kPi;
                            c.hitFlash = 1.0f;
                            ++disrupted;
                        }
                    }
                };
                disruptPass(true);
                if (disrupted < 2) disruptPass(false);
                out.trauma = std::max(out.trauma, 0.55f);
                out.particles.push_back(HelioParticleEvent{
                    {e.posXZ.x, 2.2f, e.posXZ.y}, {0.0f, 0.0f, 0.0f}, {1.0f, 0.30f, 0.28f}, 16.0f, 0.70f, 1});
                PushCallout({e.posXZ.x, 6.2f, e.posXZ.y},
                            disrupted > 0 ? (disrupted > 1 ? "OPTICS DISRUPTED!" : "OPTIC DISRUPTED!") : "EMP SHOCKWAVE!",
                            {1.0f, 0.35f, 0.25f}, 1.6f);
                if (disrupted > 0) SolveOptics();
            }
        }

        // Laser beam damage & construct damage attribution (+25% Chromatic Piercer vs shielded foes)
        if (e.hp > 0.0f) {
            float pierceMult = 1.0f + 0.25f * static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::ChromaticPiercer)]);
            for (const auto& b : beams_) {
                glm::vec2 closest(0.0f);
                float d = DistPointToSegment2D(e.posXZ, b.startXZ, b.endXZ, closest);
                if (d <= e.radius + b.width * 0.75f) {
                    float mult = DamageMultiplierFor(e.kind, b.spectrum, e.bossWeakness);
                    if (mult > 1.5f) mult *= pierceMult;
                    if (e.meltTimer > 0.0f) mult *= 1.85f;
                    if (b.spectrum != SpecWhite && (b.spectrum & SpecGreen) != 0) e.greenSuppressTimer = 1.5f;
                    float dmg = b.power * mult * dt * 1.55f;
                    e.hp -= dmg;
                    e.hitFlash = std::max(e.hitFlash, 0.6f);
                    if (b.sourceConstructId >= 0) {
                        if (auto* src = FindConstructMutable(b.sourceConstructId)) {
                            src->totalDamage += dmg;
                        }
                    }
                }
            }
        }

        // Gravity pull from Apex Singularities (distance-tapered + Boss resistance so it never stun-locks off-road!)
        if (e.hp > 0.0f) {
            for (auto& c : constructs_) {
                if (c.kind == ConstructKind::ApexSingularity) {
                    glm::vec2 toC = c.posXZ - e.posXZ;
                    float d = glm::length(toC);
                    float pullRad = 18.0f + static_cast<float>(c.pathTier[1]) * 3.0f;
                    if (d > 2.2f && d < pullRad) {
                        float falloff = std::clamp(1.0f - d / pullRad, 0.15f, 1.0f);
                        float bossResist = (e.kind == AnomalyKind::EclipseSovereign) ? 0.22f : 0.72f;
                        float pullSpd = (3.2f + static_cast<float>(c.pathTier[1]) * 1.1f) * falloff * bossResist;
                        glm::vec2 candidate = e.posXZ + (toC / d) * pullSpd * dt;
                        // Never pull enemies closer to the Solar Heart (0,0) than they already are!
                        if (glm::length(candidate) >= glm::length(e.posXZ)) {
                            e.posXZ = candidate;
                        } else {
                            e.slowTimer = std::max(e.slowTimer, 0.45f);
                        }
                        if (c.pathTier[1] >= 1) {
                            float crush = 12.0f * static_cast<float>(c.pathTier[1]) * dt;
                            e.hp -= crush;
                            c.totalDamage += crush;
                        }
                    }
                }
            }
        }

        if (e.kind == AnomalyKind::HydraCluster && e.greenSuppressTimer <= 0.0f && e.hp > 0.0f && e.hp < e.maxHp) {
            e.hp = std::min(e.maxHp, e.hp + 12.0f * dt);
        }

        if (e.hp <= 0.0f) {
            out.enemyKilled = true;
            float bMult = commander_.Telemetry().bountyMult;
            int baseB = (e.kind == AnomalyKind::EclipseSovereign) ? 260 : 22;
            int bounty = static_cast<int>(static_cast<float>(baseB) * bMult);
            if (!sandboxMode_) lumens_ += bounty;
            highScore_ += (e.kind == AnomalyKind::EclipseSovereign) ? 1000 : 50;
            char bTxt[24];
            std::snprintf(bTxt, sizeof(bTxt), "+%dL", bounty);
            PushCallout({e.posXZ.x, 2.8f, e.posXZ.y}, bTxt, {1.0f, 0.84f, 0.30f}, 0.95f);

            if (e.kind == AnomalyKind::EclipseSovereign) {
                ++bossesDefeated_;
                out.bossDefeated = true;
                out.trauma = std::max(out.trauma, 0.75f);
                PushCallout({e.posXZ.x, 5.5f, e.posXZ.y}, "SOVEREIGN SHATTERED!", {1.0f, 0.85f, 0.25f}, 2.0f);
            }
            glm::vec3 burstCol = (e.kind == AnomalyKind::PhaseWraith) ? glm::vec3(0.25f, 0.75f, 1.0f)
                               : ((e.kind == AnomalyKind::BasaltHulk) ? glm::vec3(1.0f, 0.35f, 0.15f)
                               : glm::vec3(1.0f, 0.72f, 0.25f));
            for (int k = 0; k < (e.kind == AnomalyKind::EclipseSovereign ? 24 : 8); ++k) {
                float a = static_cast<float>(k) * 0.7854f;
                out.particles.push_back(HelioParticleEvent{
                    {e.posXZ.x, 1.4f, e.posXZ.y},
                    {std::cos(a) * 12.0f, 6.0f + static_cast<float>(k % 4) * 2.5f, std::sin(a) * 12.0f},
                    burstCol * 1.8f, 0.9f, 0.65f, 0});
            }
            enemies_.erase(enemies_.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }

        // Real-time A* laser-avoidance re-pathing strictly inside the walled road
        e.aiPathTimer -= dt;
        if (e.aiPathTimer <= 0.0f && e.laneIdx < static_cast<int>(lanes_.size())) {
            e.aiPathTimer = 0.45f;
            float avoidW = (e.kind == AnomalyKind::ObsidianShard || e.kind == AnomalyKind::BasaltHulk) ? 0.15f : 0.75f;
            e.aiPathXZ = threatGrid_.FindCorridorPathAStar(e.posXZ, lanes_[e.laneIdx], avoidW, 2.4f);
            e.aiWaypointIdx = 0;
        }

        // Advance along A* dynamic path (or fallback lane spine)
        if (e.laneIdx < static_cast<int>(lanes_.size())) {
            const auto& path = !e.aiPathXZ.empty() ? e.aiPathXZ : lanes_[e.laneIdx];
            size_t& wpIdx = !e.aiPathXZ.empty() ? e.aiWaypointIdx : e.waypointIdx;
            if (wpIdx < path.size()) {
                glm::vec2 target = path[wpIdx];
                glm::vec2 delta = target - e.posXZ;
                float dist = glm::length(delta);
                if (dist < 1.35f) {
                    ++wpIdx;
                } else {
                    float spd = e.speed * (e.slowTimer > 0.0f ? 0.45f : 1.0f);
                    glm::vec2 dir = delta / dist;
                    e.posXZ += dir * spd * dt;
                    e.yawRad = std::atan2(dir.x, dir.y);
                }
            } else if (glm::length(e.posXZ) > 2.2f) {
                glm::vec2 dir = glm::normalize(-e.posXZ);
                float spd = e.speed * (e.slowTimer > 0.0f ? 0.45f : 1.0f);
                e.posXZ += dir * spd * dt;
                e.yawRad = std::atan2(dir.x, dir.y);
            }
        }

        // Immediate Solar Heart breach check matching the visual 5.2m pedestal & core!
        if (glm::length(e.posXZ) <= 5.2f + e.radius * 0.45f) {
            out.heartDamaged = true;
            float aegis = std::pow(0.70f, static_cast<float>(relicStacks_[static_cast<size_t>(RelicKind::HeartAegis)]));
            float dmg = ((e.kind == AnomalyKind::EclipseSovereign) ? 45.0f : 12.0f) * aegis;
            heartHp_ = std::max(0.0f, heartHp_ - dmg);
            out.trauma = std::max(out.trauma, 0.45f);
            commander_.Analyze(beams_, heartHp_ / std::max(heartMaxHp_, 1.0f));
            char hTxt[32];
            std::snprintf(hTxt, sizeof(hTxt), "HEART BREACHED! -%.0f", dmg);
            PushCallout({0.0f, 4.8f, 0.0f}, hTxt, {1.0f, 0.25f, 0.20f}, 1.35f);
            enemies_.erase(enemies_.begin() + static_cast<ptrdiff_t>(i));
            if (heartHp_ <= 0.01f) {
                if (sandboxMode_) {
                    heartHp_ = heartMaxHp_;
                    PushCallout({0.0f, 6.2f, 0.0f}, "SANDBOX HEART RESTORED!", {0.35f, 0.95f, 1.0f}, 1.5f);
                } else {
                    mode_ = HelioMode::Defeat;
                    out.gameOver = true;
                    return out;
                }
            }
            continue;
        }
        ++i;
    }

    return out;
}

} // namespace primordia::helioclast
