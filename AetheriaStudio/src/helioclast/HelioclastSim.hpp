#pragma once

#include "helioclast/HelioAI.hpp"
#include "helioclast/OpticalSolver.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace primordia::helioclast {

enum class RelicKind : uint8_t {
    SolarCapacitor     = 0, // +18% global laser wattage
    CryoThermalLens    = 1, // +35% reaction damage & +1.0s slow
    ChromaticPiercer   = 2, // +25% bonus vs shielded enemies
    AutoServoOverclock = 3, // -25% Commander ability cooldowns
    HeartAegis         = 4, // +25 Heart HP & -30% breach damage
    OverdriveConduit   = 5  // +35% Collector Lumen yield
};

const char* RelicName(RelicKind k) noexcept;
const char* RelicDesc(RelicKind k) noexcept;

enum class AnomalyKind : uint8_t {
    ObsidianShard    = 0,
    BasaltHulk       = 1, // Weak to Red IR
    PhaseWraith      = 2, // Weak to Blue UV
    HydraCluster     = 3, // Regenerates unless hit by Green Harmonic
    UmbraStalker     = 4, // Cloaked; weak to White Apex
    ChromeSprinter   = 5, // High speed
    ShadowEater      = 6, // Drains Lumens if near collectors
    EclipseSovereign = 7  // Boss every 5th wave
};

struct AnomalyEnemy {
    int id = 0;
    AnomalyKind kind = AnomalyKind::ObsidianShard;
    glm::vec2 posXZ{0.0f};
    float yawRad = 0.0f;
    float hp = 100.0f;
    float maxHp = 100.0f;
    float speed = 6.0f;
    float radius = 1.6f;
    int laneIdx = 0;
    size_t waypointIdx = 0;
    uint8_t bossWeakness = SpecBlue;
    float bossCycleTimer = 0.0f;
    int bossSkullsTriggered = 0;
    float burnTimer = 0.0f;
    float slowTimer = 0.0f;
    float meltTimer = 0.0f;
    float greenSuppressTimer = 0.0f;
    float hitFlash = 0.0f;

    // Real-time A* laser-avoidance path state
    std::vector<glm::vec2> aiPathXZ;
    size_t aiWaypointIdx = 0;
    float aiPathTimer = 0.0f;
};

struct HelioParticleEvent {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    glm::vec3 color{1.0f};
    float size = 1.0f;
    float life = 0.8f;
    int kind = 0; // 0=spark, 1=shockwave ring
};

struct FloatingCallout {
    glm::vec3 pos{0.0f};
    std::string text;
    glm::vec3 color{1.0f};
    float age = 0.0f;
    float life = 1.25f;
};

struct OnboardingState {
    bool movedOrRotated = false;
    bool placedConstruct = false;
    bool startedWave = false;
    bool completed = false;
};

struct HelioTickOutput {
    bool waveCleared = false;
    bool bossDefeated = false;
    bool thermalShockTriggered = false;
    int reactionTriggeredKind = -1; // 0=ThermalShock, 1=HarmonicMelt, 2=CryoShatter
    bool novaTriggered = false;
    bool orbitalStrikeFired = false;
    bool enemyKilled = false;
    bool heartDamaged = false;
    bool gameOver = false;
    bool victory = false;
    float trauma = 0.0f;
    std::vector<HelioParticleEvent> particles;
};

enum class HelioMode : uint8_t {
    Playing = 0,
    Paused  = 1,
    Victory = 2,
    Defeat  = 3
};

enum class PlacementStatus : uint8_t {
    Valid = 0,
    TooCloseToHeart,
    OutOfBounds,
    OnEnemyPath,
    OnSpawnPortal,
    OnEmitter,
    OnPillar,
    OverlappingConstruct
};

class HelioclastSim {
public:
    static constexpr float kArenaRadius = 82.0f;
    static constexpr int kMaxCampaignWaves = 20;

    void Initialize(int arenaIdx = 0, bool sandboxMode = false);

    HelioTickOutput StepTick(float dt, int manualAimConstructId = -1, bool freezeCombat = false);

    static const char* PlacementStatusText(PlacementStatus s) noexcept;
    PlacementStatus CheckPlacement(glm::vec2 posXZ, int ignoreConstructId = -1) const noexcept;
    bool CanPlaceAt(glm::vec2 posXZ, int ignoreConstructId = -1) const noexcept;
    int PlaceConstruct(ConstructKind kind, glm::vec2 posXZ, float yawRad = 0.0f);
    bool MoveConstruct(int id, glm::vec2 newPosXZ);
    bool RotateConstruct(int id, float deltaRad);
    bool SetConstructYaw(int id, float yawRad);
    bool SetConstructTargetMode(int id, TargetPriority mode);
    bool SellConstruct(int id);
    int SellRefund(int id) const noexcept;
    bool UpgradeConstruct(int id, int path);
    bool CanUpgrade(int id, int path) const noexcept;
    int UpgradeCost(ConstructKind kind, int path, int nextTier) const noexcept;
    static int ConstructCost(ConstructKind kind) noexcept;

    void PreviewPlacementOptics(ConstructKind kind, glm::vec2 posXZ, float yawRad, std::vector<BeamSegment>& outBeams) const;

    void SetSelectedConstruct(int id) noexcept { selectedConstructId_ = id; }
    int SelectedConstructId() const noexcept { return selectedConstructId_; }
    const OpticalConstruct* FindConstruct(int id) const noexcept;
    OpticalConstruct* FindConstructMutable(int id) noexcept;
    int PickConstructAt(glm::vec2 posXZ, float maxDist = 4.2f) const noexcept;
    bool ComputeAimHandlePosXZ(const OpticalConstruct& c, glm::vec2& outPosXZ) const noexcept;

    void SetSunAngleDeg(float deg);
    float SunAngleDeg() const noexcept { return sunAngleDeg_; }

    bool StartNextWave();
    void SpawnBossNow();
    void SpawnShowcaseBossRig();
    void GenerateAIArena(uint32_t seed, bool sandboxMode);
    void ClearArenaConstructs();
    bool PickRelic(int choiceIdx);
    void ApplyStoryLoadout(int bonusLumens, float bonusMaxHp, float wattageMult, float flareDurMult, float cdMult);

    bool TriggerSolarFlare();
    bool TriggerChromaticNova();
    bool TriggerOrbitalStrike(glm::vec2 targetXZ);

    HelioMode Mode() const noexcept { return mode_; }
    void SetMode(HelioMode m) noexcept { mode_ = m; }
    void TogglePause() noexcept;

    int ArenaIndex() const noexcept { return arenaIdx_; }
    const char* ArenaName() const noexcept;
    bool IsSandbox() const noexcept { return sandboxMode_; }
    bool IsBossShowcase() const noexcept { return isBossShowcase_; }
    bool IsEndless() const noexcept { return endlessMode_; }
    void SetEndless(bool e) noexcept { endlessMode_ = e; }
    void ContinueEndless();
    bool AutoStartWaves() const noexcept { return autoStartWaves_; }
    void SetAutoStartWaves(bool a) noexcept { autoStartWaves_ = a; }

    float HeartHp() const noexcept { return heartHp_; }
    float HeartMaxHp() const noexcept { return heartMaxHp_; }
    int Lumens() const noexcept { return lumens_; }
    float LumensPerSec() const noexcept { return lumensPerSec_; }
    int Wave() const noexcept { return wave_; }
    bool WaveActive() const noexcept { return waveActive_; }
    int EnemiesRemainingInWave() const noexcept { return static_cast<int>(enemies_.size() + spawnQueue_.size()); }
    bool WaitingForFirstWave() const noexcept { return waitingForFirstWave_; }
    float WaveCountdown() const noexcept { return waveCountdown_; }
    float SolarFlareTimer() const noexcept { return solarFlareTimer_; }
    float SolarFlareCooldown() const noexcept { return solarFlareCooldown_; }
    float NovaCooldown() const noexcept { return novaCooldown_; }
    float OrbitalCooldown() const noexcept { return orbitalCooldown_; }
    float OrbitalStrikeTimer() const noexcept { return orbitalStrikeTimer_; }
    glm::vec2 OrbitalStrikePosXZ() const noexcept { return orbitalStrikePosXZ_; }
    int BestWaveReached() const noexcept { return bestWaveReached_; }
    int BossesDefeated() const noexcept { return bossesDefeated_; }
    int ThermalShocksTotal() const noexcept { return thermalShocksTotal_; }
    int HighScore() const noexcept { return highScore_; }
    int ComboCount() const noexcept { return comboCount_; }
    float ComboTimer() const noexcept { return comboTimer_; }
    const OnboardingState& Onboarding() const noexcept { return onboarding_; }

    // AI & Relic & LUX Companion State
    const HelioThreatGrid& ThreatGrid() const noexcept { return threatGrid_; }
    const CommanderTelemetry& Commander() const noexcept { return commander_.Telemetry(); }
    bool IsAIArena() const noexcept { return isAIArena_; }
    uint32_t AIArenaSeed() const noexcept { return aiArenaSeed_; }
    int ArenaFitnessScore() const noexcept { return arenaFitness_; }
    const std::string& ArenaTitle() const noexcept { return arenaTitle_; }
    const std::vector<glm::vec2>& ArenaPillarsXZ() const noexcept { return arenaPillarsXZ_; }
    const std::vector<glm::vec2>& TacticalPadsXZ() const noexcept { return tacticalPadsXZ_; }

    bool IsRelicDraftOpen() const noexcept { return relicDraftOpen_; }
    const std::array<RelicKind, 3>& DraftChoices() const noexcept { return draftChoices_; }
    int RelicStacks(RelicKind k) const noexcept { return relicStacks_[static_cast<size_t>(k)]; }
    int TotalRelics() const noexcept;

    const std::string& LuxMessage() const noexcept { return luxMessage_; }
    int LuxMood() const noexcept { return luxMood_; } // 0=Happy, 1=Tip, 2=Alert, 3=Excited
    uint64_t LuxMessageRevision() const noexcept { return luxRevision_; }

    std::string NextWavePreviewText() const;

    const std::vector<SolarEmitter>& Emitters() const noexcept { return emitters_; }
    const std::vector<OpticalConstruct>& Constructs() const noexcept { return constructs_; }
    const std::vector<BeamSegment>& Beams() const noexcept { return beams_; }
    const std::vector<BeamReaction>& Reactions() const noexcept { return reactions_; }
    const std::vector<AnomalyEnemy>& Enemies() const noexcept { return enemies_; }
    const std::vector<std::vector<glm::vec2>>& Lanes() const noexcept { return lanes_; }
    const std::vector<FloatingCallout>& Callouts() const noexcept { return callouts_; }
    const AnomalyEnemy* ActiveBoss() const noexcept;

    static float DamageMultiplierFor(AnomalyKind kind, uint8_t beamMask, uint8_t bossWeakness) noexcept;
    static const char* AnomalyName(AnomalyKind kind) noexcept;

private:
    void BuildArenaLayout(int arenaIdx);
    void BuildTacticalPads();
    glm::vec2 FindNearestLegalSpot(glm::vec2 desired, int ignoreConstructId = -1) const noexcept;
    void PlaceStarterRig();
    void SolveOptics();
    void UpdateOverclockAuras();
    void OpenRelicDraft();
    void SetLux(const std::string& msg, int mood);
    void SpawnWaveQueue(int waveNum);
    void SpawnEnemy(AnomalyKind kind, int laneIdx, float hpScale);
    void PushCallout(glm::vec3 pos, const std::string& text, glm::vec3 color, float life = 1.25f);

    OpticalSolver solver_;
    HelioThreatGrid threatGrid_;
    HelioWaveCommander commander_;
    bool isAIArena_ = false;
    uint32_t aiArenaSeed_ = 1001u;
    int arenaFitness_ = 90;
    std::string arenaTitle_ = "Solar Observatory";
    std::vector<glm::vec2> arenaPillarsXZ_;
    std::vector<glm::vec2> tacticalPadsXZ_;

    std::array<int, 6> relicStacks_{};
    bool relicDraftOpen_ = false;
    std::array<RelicKind, 3> draftChoices_{RelicKind::SolarCapacitor, RelicKind::CryoThermalLens, RelicKind::ChromaticPiercer};

    std::string luxMessage_ = "Welcome! Drag the Mirror or its Gold Orb to aim lasers, then click START WAVE 1!";
    int luxMood_ = 1;
    uint64_t luxRevision_ = 1;
    int highScore_ = 0;
    int arenaIdx_ = 0;
    bool sandboxMode_ = false;
    bool isBossShowcase_ = false;
    bool endlessMode_ = false;
    bool autoStartWaves_ = true;
    bool waitingForFirstWave_ = true;
    HelioMode mode_ = HelioMode::Playing;

    float sunAngleDeg_ = 26.0f;
    float heartHp_ = 100.0f;
    float heartMaxHp_ = 100.0f;
    int lumens_ = 420;
    float lumensPerSec_ = 0.0f;
    float lumensAccum_ = 0.0f;

    int wave_ = 1;
    bool waveActive_ = false;
    float waveCountdown_ = 12.0f;
    float spawnTimer_ = 0.0f;
    std::vector<AnomalyKind> spawnQueue_;

    float solarFlareTimer_ = 0.0f;
    float solarFlareCooldown_ = 0.0f;
    float novaCooldown_ = 0.0f;
    float orbitalCooldown_ = 0.0f;
    float orbitalStrikeTimer_ = 0.0f;
    glm::vec2 orbitalStrikePosXZ_{0.0f};
    float reactionPulseTimer_ = 0.0f;
    float reactionAudioCooldown_ = 0.0f;
    float bossDisruptCooldown_ = 0.0f;
    float beamParticleTimer_ = 0.0f;

    int comboCount_ = 0;
    float comboTimer_ = 0.0f;
    OnboardingState onboarding_{};

    int nextConstructId_ = 1;
    int nextEnemyId_ = 1;
    int selectedConstructId_ = -1;
    int bestWaveReached_ = 0;
    int bossesDefeated_ = 0;
    int thermalShocksTotal_ = 0;
    float loadoutWattageMult_ = 1.0f;
    float loadoutFlareDurMult_ = 1.0f;
    float loadoutCdMult_ = 1.0f;

    std::vector<SolarEmitter> emitters_;
    std::vector<OpticalConstruct> constructs_;
    std::vector<BeamSegment> beams_;
    std::vector<BeamReaction> reactions_;
    std::vector<AnomalyEnemy> enemies_;
    std::vector<std::vector<glm::vec2>> lanes_;
    std::vector<FloatingCallout> callouts_;
};

} // namespace primordia::helioclast
