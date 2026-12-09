#include <doctest/doctest.h>

#include "core/Camera.hpp"
#include "core/Rng.hpp"
#include "core/TimeStep.hpp"
#include "game/BreathController.hpp"
#include "game/LevelLoader.hpp"
#include "game/Objectives.hpp"
#include "game/VillagerSystem.hpp"
#include "harness/CommandLine.hpp"
#include "harness/ScriptRunner.hpp"
#include "helioclast/HelioclastSim.hpp"
#include "helioclast/OpticalSolver.hpp"
#include "rhi/GpuTypes.hpp"
#include "sim/IslandAI.hpp"
#include "sim/IslandGenerator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <vector>

using namespace primordia;

TEST_CASE("PCG Rng is deterministic and bounded in [0, 1)") {
    Rng a(12345ULL);
    Rng b(12345ULL);
    Rng c(99999ULL);

    bool differsFromC = false;
    for (int i = 0; i < 200; ++i) {
        uint32_t va = a.NextU32();
        uint32_t vb = b.NextU32();
        uint32_t vc = c.NextU32();
        CHECK(va == vb);
        if (va != vc) differsFromC = true;
    }
    CHECK(differsFromC);

    for (int i = 0; i < 500; ++i) {
        float f = a.NextFloat01();
        CHECK(f >= 0.0f);
        CHECK(f < 1.0f);
    }
}

TEST_CASE("GpuTypes structs obey strict 16-byte std140/std430 alignment") {
    CHECK(sizeof(rhi::CameraUBO) % 16 == 0);
    CHECK(sizeof(rhi::LightingUBO) % 16 == 0);
    CHECK(sizeof(rhi::ObjectUBO) % 16 == 0);
    CHECK(sizeof(rhi::PostFxUBO) % 16 == 0);
    CHECK(sizeof(rhi::FluidSimUBO) % 16 == 0);
    CHECK(sizeof(rhi::BrushUBO) % 16 == 0);
    CHECK(sizeof(rhi::SimMetricsGPU) % 16 == 0);
    CHECK(sizeof(rhi::InstanceDataGPU) % 16 == 0);
    CHECK(sizeof(rhi::ParticleGPU) % 16 == 0);
    CHECK(sizeof(rhi::DrawElementsIndirectCmdTight) == 20u);
}

TEST_CASE("Reversed-Z projection maps near->1.0, far->0.0, and round-trips depth accurately") {
    Camera cam;
    cam.SetViewport(1280, 720);
    glm::mat4 p = cam.GetReversedZProj();

    auto ndcZAtEyeDist = [&](float d) {
        glm::vec4 clip = p * glm::vec4(0.0f, 0.0f, -d, 1.0f);
        return clip.z / clip.w;
    };

    float zNear = ndcZAtEyeDist(cam.NearPlane());
    float zMid  = ndcZAtEyeDist(50.0f);
    float zFar  = ndcZAtEyeDist(cam.FarPlane());

    CHECK(zNear == doctest::Approx(1.0f).epsilon(1e-5));
    CHECK(zFar  == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(zNear > zMid);
    CHECK(zMid > zFar);

    const float testDists[] = {0.25f, 1.0f, 12.5f, 80.0f, 450.0f, 1600.0f};
    for (float d : testDists) {
        float ndc = ndcZAtEyeDist(d);
        float recovered = cam.LinearizeReversedZ(ndc);
        CHECK(recovered == doctest::Approx(d).epsilon(1e-4));
    }

    // Frustum planes must classify the look target as strictly inside and points behind the camera as outside
    glm::vec4 planes[6]{};
    cam.ExtractFrustumPlanes(planes);
    const glm::vec3 insidePt = cam.Target();
    const glm::vec3 behindPt = cam.Position() - cam.Forward() * 40.0f;
    bool allInside = true;
    bool anyOutsideBehind = false;
    for (int i = 0; i < 6; ++i) {
        CHECK(glm::length(glm::vec3(planes[i])) == doctest::Approx(1.0f).epsilon(1e-4));
        if (glm::dot(glm::vec3(planes[i]), insidePt) + planes[i].w < 0.0f) allInside = false;
        if (glm::dot(glm::vec3(planes[i]), behindPt) + planes[i].w < 0.0f) anyOutsideBehind = true;
    }
    CHECK(allInside);
    CHECK(anyOutsideBehind);
}

TEST_CASE("Procedural volcanic archipelago has flat village/totem terraces, foliage, and determinism invariants") {
    sim::IslandParams params;
    params.gridResolution = 128;
    params.seed = 42;

    auto islandA = sim::GenerateVolcanicIsland(params);
    auto islandB = sim::GenerateVolcanicIsland(params);

    params.seed = 777;
    auto islandC = sim::GenerateVolcanicIsland(params);

    CHECK(islandA.stats.nanCount == 0u);
    CHECK(islandA.stats.deterministicHash == islandB.stats.deterministicHash);
    CHECK(islandA.stats.deterministicHash != islandC.stats.deterministicHash);

    CHECK(islandA.stats.maxHeight > 25.0f);
    CHECK(islandA.stats.edgeMaxHeight < params.seaLevel);
    CHECK(islandA.stats.landFraction > 0.14f);
    CHECK(islandA.stats.landFraction < 0.65f);
    CHECK(islandA.foliage.size() > 100u);

    // Carved village and totem plateaus must be visibly flat and dry
    CHECK(islandA.stats.villageSpot.y > 2.5f);
    CHECK(islandA.stats.villageSlopeMax < 0.05f);
    CHECK(islandA.stats.totemSpot.y >= 9.0f);
    CHECK(islandA.stats.totemSlopeMax < 0.06f);

    for (size_t i = 0; i < islandA.normals.size(); i += 17) {
        float len = glm::length(islandA.normals[i]);
        CHECK(std::isfinite(len));
        CHECK(len == doctest::Approx(1.0f).epsilon(1e-4));
        CHECK(islandA.normals[i].y > 0.0f);
    }
}

TEST_CASE("Mei/Decaudin/Hu virtual-pipe proportional flux scaling conserves closed-basin volume") {
    constexpr int N = 16;
    constexpr float l = 1.0f;
    constexpr float dt = 1.0f / 240.0f;
    constexpr float g = 9.81f;
    constexpr float A = 1.6f;

    std::vector<float> b(N * N, 0.0f);
    std::vector<float> w(N * N, 0.0f);
    std::vector<glm::vec4> flux(N * N, glm::vec4(0.0f));
    std::vector<glm::vec4> fluxNext(N * N, glm::vec4(0.0f));
    std::vector<float> wNext(N * N, 0.0f);

    // Sloped bowl with a tall water column dropped off-center
    for (int z = 0; z < N; ++z) {
        for (int x = 0; x < N; ++x) {
            float dx = static_cast<float>(x) - 7.5f;
            float dz = static_cast<float>(z) - 7.5f;
            b[z * N + x] = 0.08f * (dx * dx + dz * dz);
            if (x >= 3 && x <= 6 && z >= 4 && z <= 7) {
                w[z * N + x] = 4.0f;
            }
        }
    }

    auto sumVolume = [&](const std::vector<float>& water) {
        double s = 0.0;
        for (float v : water) s += static_cast<double>(v) * (l * l);
        return s;
    };
    const double initVol = sumVolume(w);

    for (int step = 0; step < 500; ++step) {
        const float accel = dt * A * (g / l);
        for (int z = 0; z < N; ++z) {
            for (int x = 0; x < N; ++x) {
                int i = z * N + x;
                float hC = b[i] + w[i];
                glm::vec4 f = flux[i];
                float fL = (x > 0)     ? std::max(0.0f, f.x * 0.996f + accel * (hC - (b[i - 1] + w[i - 1]))) : 0.0f;
                float fR = (x < N - 1) ? std::max(0.0f, f.y * 0.996f + accel * (hC - (b[i + 1] + w[i + 1]))) : 0.0f;
                float fT = (z > 0)     ? std::max(0.0f, f.z * 0.996f + accel * (hC - (b[i - N] + w[i - N]))) : 0.0f;
                float fB = (z < N - 1) ? std::max(0.0f, f.w * 0.996f + accel * (hC - (b[i + N] + w[i + N]))) : 0.0f;
                float fSum = fL + fR + fT + fB;
                float K = (fSum > 1e-9f) ? std::min(1.0f, (w[i] * l * l * 0.999999f) / (fSum * dt)) : 0.0f;
                fluxNext[i] = glm::vec4(fL, fR, fT, fB) * K;
            }
        }
        for (int z = 0; z < N; ++z) {
            for (int x = 0; x < N; ++x) {
                int i = z * N + x;
                float inL = (x > 0)     ? fluxNext[i - 1].y : 0.0f;
                float inR = (x < N - 1) ? fluxNext[i + 1].x : 0.0f;
                float inT = (z > 0)     ? fluxNext[i - N].w : 0.0f;
                float inB = (z < N - 1) ? fluxNext[i + N].z : 0.0f;
                glm::vec4 fOut = fluxNext[i];
                float dV = dt * ((inL + inR + inT + inB) - (fOut.x + fOut.y + fOut.z + fOut.w));
                wNext[i] = std::max(0.0f, w[i] + dV / (l * l));
                CHECK(std::isfinite(wNext[i]));
            }
        }
        w.swap(wNext);
        flux.swap(fluxNext);
    }

    const double endVol = sumVolume(w);
    const double driftPct = std::abs(endVol - initVol) / initVol * 100.0;
    CHECK(driftPct < 0.01);
}

TEST_CASE("CommandLine and ScriptRunner parse M1/M2 harness commands cleanly") {
    const char* argv[] = {
        "primordia.exe", "--headless", "--ticks", "120", "--seed", "7",
        "--capture", "60,30,60", "--view", "water", "--set", "sun.elevation=18"
    };
    auto opts = harness::ParseCommandLine(12, argv);
    CHECK(opts.headless == true);
    CHECK(opts.ticks == 120u);
    CHECK(opts.seed == 7u);
    CHECK(opts.initialView == "water");
    REQUIRE(opts.captureTicks.size() == 2u);

    harness::ScriptRunner sr;
    REQUIRE(sr.LoadFromString(
        "water_mode closed\n"
        "reset_water empty\n"
        "spawn_water 0 0 12 3.5\n"
        "step_sim 1000\n"
        "tsunami south 5.0 90\n"
        "shot done\n"));
    auto cmds = sr.AdvanceTick();
    REQUIRE(cmds.size() == 6u);
    CHECK(cmds[0].type == harness::ScriptCmdType::WaterMode);
    CHECK(cmds[0].flag == true);
    CHECK(cmds[2].type == harness::ScriptCmdType::SpawnWater);
    CHECK(cmds[3].type == harness::ScriptCmdType::StepSim);
    CHECK(cmds[3].waitTicks == 1000u);
    CHECK(cmds[4].type == harness::ScriptCmdType::Tsunami);
    CHECK(cmds[4].iVal == 3);
}

TEST_CASE("Viscous lava temperature mobility slows cooling flows and lava+water forms obsidian cleanly") {
    auto mobility = [](float tempC) {
        float t = std::clamp((tempC - 500.0f) / 620.0f, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    CHECK(mobility(1200.0f) == doctest::Approx(1.0f));
    CHECK(mobility(800.0f) < mobility(1100.0f));
    CHECK(mobility(500.0f) == doctest::Approx(0.0f));

    // Verify lava + water reaction strictly consumes both fluids and raises bedrock obsidian height
    float lavaH = 1.2f;
    float waterH = 1.5f;
    float bedH = 0.0f;
    float obs = 0.0f;
    for (int i = 0; i < 10; ++i) {
        float react = std::min(lavaH, waterH * 0.72f) * 0.80f;
        lavaH -= react;
        waterH = std::max(0.0f, waterH - react * 1.45f);
        bedH += react * 1.55f;
        obs = std::min(1.0f, obs + react * 2.8f);
    }
    CHECK(lavaH < 0.25f);
    CHECK(waterH < 0.25f);
    CHECK(bedH > 1.3f);
    CHECK(obs == doctest::Approx(1.0f));
}

TEST_CASE("BreathController ray-intersects island, siphons water/sand, and pours deterministically") {
    sim::IslandParams params;
    params.gridResolution = 128;
    params.seed = 42;
    auto hf = sim::GenerateVolcanicIsland(params);

    Camera cam;
    cam.SetViewport(1280, 720);
    cam.SetLookTarget(glm::vec3(0.0f, 5.0f, 0.0f), 200.0f, 20.0f, 35.0f);

    game::BreathController breath;
    CHECK(breath.UpdateCursorFromMouse(cam, hf, 640.0f, 360.0f, 1280.0f, 720.0f));

    // Inhale water from ocean probe -> orb fills up with Water
    breath.SyncGpuCursorProbe(glm::vec4(-6.0f, 0.0f, 6.0f, 0.0f), 0.0f);
    for (int i = 0; i < 40; ++i) {
        auto ubo = breath.StepTick(true, false, 1.0f / 60.0f);
        CHECK(ubo.cursorPosRad.w == doctest::Approx(1.0f));
        CHECK(ubo.matAmount.x == doctest::Approx(2.0f)); // Water
    }
    CHECK(breath.State().carried == game::BreathMaterial::Water);
    CHECK(breath.State().fill > 0.45f);
    CHECK(breath.OrbWorldRadius() > 2.2f);

    // Exhale water -> drains smoothly back to Empty
    for (int i = 0; i < 90; ++i) {
        breath.StepTick(false, true, 1.0f / 60.0f);
    }
    CHECK(breath.State().fill == doctest::Approx(0.0f));
    CHECK(breath.State().carried == game::BreathMaterial::None);

    // Verify 4th element (Fertile Soil) & 16-node Spirit ribbon trail
    breath.SetPickupFilter(game::BreathMaterial::Soil);
    breath.SyncGpuCursorProbe(glm::vec4(6.0f, 3.0f, 0.0f, 0.0f), 0.0f);
    for (int i = 0; i < 30; ++i) {
        breath.StepTick(true, false, 1.0f / 60.0f);
        breath.UpdateRibbon(1.0f / 60.0f, i * (1.0f / 60.0f));
    }
    CHECK(breath.State().carried == game::BreathMaterial::Soil);
    CHECK(breath.State().fill > 0.3f);
    CHECK(glm::length(breath.RibbonPoints()[15] - breath.RibbonPoints()[0]) > 0.01f);
}

TEST_CASE("64x64 BFS walkability solver detects connected islands, severed moats, and sand bridges") {
    uint32_t bits[128]{};
    auto setWalk = [&](int x, int y, bool val) {
        uint32_t b = static_cast<uint32_t>(y * 64 + x);
        if (val) bits[b >> 5u] |= (1u << (b & 31u));
        else     bits[b >> 5u] &= ~(1u << (b & 31u));
    };

    // Build two islands separated by a 4-cell ocean strait at x = 30..33
    for (int y = 20; y <= 44; ++y) {
        for (int x = 14; x <= 29; ++x) setWalk(x, y, true);
        for (int x = 34; x <= 50; ++x) setWalk(x, y, true);
    }
    const glm::vec2 villageXZ(55.0f, 0.0f); // x ~ 43
    const glm::vec2 totemXZ(-55.0f, 0.0f);  // x ~ 20

    std::vector<glm::vec2> pathPts;
    CHECK(game::HasSafeWalkablePath64(bits, villageXZ, totemXZ, 300.0f, &pathPts) == false);
    CHECK(pathPts.empty());

    // Sculpt a 2-cell wide sand causeway bridge across the strait -> BFS must immediately link & trace waypoints!
    for (int x = 29; x <= 34; ++x) {
        setWalk(x, 32, true);
        setWalk(x, 33, true);
    }
    CHECK(game::HasSafeWalkablePath64(bits, villageXZ, totemXZ, 300.0f, &pathPts) == true);
    CHECK(pathPts.size() >= 6);
    CHECK(glm::length(pathPts.front() - villageXZ) < 1e-3f);
    CHECK(glm::length(pathPts.back() - totemXZ) < 1e-3f);
}

TEST_CASE("All 12 curated JSON archipelago levels load with valid schema and non-empty disasters") {
    auto levels = game::LevelLoader::LoadAllLevels();
    REQUIRE(levels.size() == 12u);
    CHECK(levels[0].id == "L01");
    CHECK(levels[11].id == "L12");
    for (const auto& lv : levels) {
        CHECK(!lv.name.empty());
        CHECK(lv.durationSec >= 60.0f);
        CHECK(!lv.disasters.empty());
        CHECK(lv.powers.petrify + lv.powers.rain + lv.powers.uplift + lv.powers.still + lv.powers.meteor >= 5);
    }
}

TEST_CASE("All 6 IslandArchetype procedural generators produce finite multi-village & multi-totem islands") {
    for (int a = 0; a < 6; ++a) {
        sim::IslandParams p;
        p.gridResolution = 128;
        p.seed = static_cast<uint64_t>(100 + a);
        p.archetype = static_cast<sim::IslandArchetype>(a);
        auto hf = sim::GenerateVolcanicIsland(p);
        CHECK(hf.stats.nanCount == 0u);
        CHECK(hf.stats.edgeMaxHeight < -3.0f);
        CHECK(hf.stats.villages.size() >= 1u);
        CHECK(hf.stats.totems.size() >= 2u);
        CHECK(hf.stats.villageSlopeMax < 0.08f);
        CHECK(hf.stats.totemSlopeMax < 0.08f);
    }
}

TEST_CASE("VillagerSystem Shamans march along BFS path and awaken Totem Shrine") {
    sim::IslandParams p;
    p.gridResolution = 128;
    p.seed = 42;
    p.archetype = sim::IslandArchetype::VolcanicCove;
    auto hf = sim::GenerateVolcanicIsland(p);

    game::VillagerSystem vs;
    vs.InitializeFromIsland(hf);
    CHECK(vs.ActiveVillagerCount() >= 15);
    CHECK(vs.AwakenedTotemCount() == 0);

    // Mark entire 64x64 grid walkable so Shamans march straight to Totems and dance!
    uint32_t walkBits[128];
    for (auto& w : walkBits) w = 0xFFFFFFFFu;
    std::vector<float> hps(hf.stats.villages.size(), 100.0f);
    std::vector<bool> safes(hf.stats.villages.size(), true);

    bool anyAwakened = false;
    for (int tick = 0; tick < 1800; ++tick) {
        auto out = vs.StepTick(1.0f / 60.0f, hf, walkBits, hps, safes);
        if (!out.newlyAwakenedTotemPowers.empty()) anyAwakened = true;
    }
    CHECK(anyAwakened == true);
    CHECK(vs.AwakenedTotemCount() >= 1);
    for (int tick = 0; tick < 200; ++tick) {
        vs.StepTick(1.0f / 60.0f, hf, walkBits, hps, safes);
    }
    CHECK(vs.Totems()[0].buildProgress > 0.5f);
    CHECK(hf.stats.landFraction > 0.30f);
    CHECK(hf.stats.naturePods.size() >= 2u);
}

TEST_CASE("Symmetric sand talus slumping strictly conserves total sand volume") {
    constexpr int N = 16;
    constexpr float talus = 0.40f;
    std::vector<float> sand(N * N, 0.0f);
    std::vector<float> next(N * N, 0.0f);
    sand[8 * N + 8] = 12.0f; // Tall steep sand spire
    sand[8 * N + 7] = 6.0f;

    auto totalSand = [&](const std::vector<float>& s) {
        double sum = 0.0;
        for (float v : s) sum += v;
        return sum;
    };
    const double initSum = totalSand(sand);
    const int dx[4] = {-1, 1, 0, 0};
    const int dy[4] = {0, 0, -1, 1};

    for (int step = 0; step < 80; ++step) {
        for (int y = 0; y < N; ++y) {
            for (int x = 0; x < N; ++x) {
                float sC = sand[y * N + x];
                float net = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    int nx = x + dx[k], ny = y + dy[k];
                    if (nx < 0 || nx >= N || ny < 0 || ny >= N) continue;
                    float sN = sand[ny * N + nx];
                    float diff = sC - sN;
                    if (diff > talus && sC > 1e-4f)      net -= std::min((diff - talus) * 0.16f, sC * 0.18f);
                    else if (-diff > talus && sN > 1e-4f) net += std::min(((-diff) - talus) * 0.16f, sN * 0.18f);
                }
                next[y * N + x] = std::max(0.0f, sC + net);
            }
        }
        sand.swap(next);
    }
    CHECK(totalSand(sand) == doctest::Approx(initSum).epsilon(1e-4));
    CHECK(sand[8 * N + 8] < 5.0f); // Spire naturally slumped outward into realistic cone!
}

TEST_CASE("HELIOCLAST OpticalSolver splits RGB via Snell dispersion, reflects, and triggers Thermal-Shock") {
    using namespace primordia::helioclast;
    OpticalSolver solver;
    std::vector<SolarEmitter> emitters = {
        SolarEmitter{glm::vec2(-40.0f, 0.0f), glm::vec2(1.0f, 0.0f), SpecWhite, 20.0f, 0.9f}
    };
    std::vector<OpticalConstruct> constructs;
    OpticalConstruct prism;
    prism.id = 1;
    prism.kind = ConstructKind::DispersionPrism;
    prism.posXZ = glm::vec2(-10.0f, 0.0f);
    prism.yawRad = 0.0f;
    constructs.push_back(prism);

    // Mirror catches Blue (+0.30 rad) and bounces it down-left across Green & Red (-0.30 rad)
    OpticalConstruct mir;
    mir.id = 2;
    mir.kind = ConstructKind::HeliostatMirror;
    mir.posXZ = glm::vec2(12.0f, 6.8f);
    mir.yawRad = -1.85f;
    constructs.push_back(mir);

    std::vector<BeamSegment> beams;
    std::vector<BeamReaction> reacts;
    solver.Solve(emitters, constructs, 58.0f, beams, reacts);

    bool hasRed = false, hasGreen = false, hasBlue = false;
    for (const auto& b : beams) {
        if (b.spectrum == SpecRed) hasRed = true;
        if (b.spectrum == SpecGreen) hasGreen = true;
        if (b.spectrum == SpecBlue) hasBlue = true;
    }
    CHECK(hasRed);
    CHECK(hasGreen);
    CHECK(hasBlue);
    CHECK(beams.size() >= 5u);
    CHECK(reacts.size() >= 1u);
}

TEST_CASE("HELIOCLAST HelioclastSim enforces Bloons 5-2-0 crosspath caps, wavelength counters, and Boss waves") {
    using namespace primordia::helioclast;
    HelioclastSim sim;
    sim.Initialize(0, true); // Optical Sandbox (infinite Lumens)

    int mId = sim.PlaceConstruct(ConstructKind::HeliostatMirror, glm::vec2(20.0f, 20.0f), 0.0f);
    CHECK(mId > 0);

    // Upgrade Path 0 to Tier 5, Path 1 to Tier 2 -> valid 5-2-0!
    for (int i = 0; i < 5; ++i) CHECK(sim.UpgradeConstruct(mId, 0));
    for (int i = 0; i < 2; ++i) CHECK(sim.UpgradeConstruct(mId, 1));
    CHECK_FALSE(sim.CanUpgrade(mId, 1)); // Path 1 capped at 2 because Path 0 > 2
    CHECK_FALSE(sim.CanUpgrade(mId, 2)); // 3rd path blocked (max 2 paths)

    // Orthogonal wavelength counter multipliers
    CHECK(HelioclastSim::DamageMultiplierFor(AnomalyKind::BasaltHulk, SpecRed, SpecBlue) > 2.0f);
    CHECK(HelioclastSim::DamageMultiplierFor(AnomalyKind::BasaltHulk, SpecBlue, SpecBlue) < 0.5f);
    CHECK(HelioclastSim::DamageMultiplierFor(AnomalyKind::PhaseWraith, SpecBlue, SpecBlue) > 2.0f);
    CHECK(HelioclastSim::DamageMultiplierFor(AnomalyKind::UmbraStalker, SpecWhite, SpecBlue) > 2.0f);

    // Boss spawn & Solar Flare overdrive
    sim.SpawnBossNow();
    CHECK(sim.ActiveBoss() != nullptr);
    CHECK(sim.TriggerSolarFlare());
    for (int t = 0; t < 30; ++t) {
        sim.StepTick(1.0f / 60.0f);
    }
    CHECK(sim.Beams().size() >= 3u);
}

TEST_CASE("HELIOCLAST MoveConstruct, quiet Thermal-Shock without enemies, Wave-1 Prep, and Pentaprism 5-way split") {
    using namespace primordia::helioclast;

    // 1. Wave 1 starts with a prep countdown (zero idle income & silent Thermal-Shock), then auto-starts!
    HelioclastSim sim;
    sim.Initialize(0, false);
    CHECK_FALSE(sim.WaveActive());
    CHECK(sim.AutoStartWaves());
    CHECK(!sim.Reactions().empty()); // Starter rig has beam crossings ready, but NO enemies yet!
    const int startLumens = sim.Lumens();

    for (int t = 0; t < 300; ++t) { // 5.0s into the 12.0s prep countdown
        auto out = sim.StepTick(1.0f / 60.0f);
        CHECK_FALSE(out.thermalShockTriggered); // Must NOT boom when no enemies are hit!
    }
    CHECK_FALSE(sim.WaveActive());
    CHECK(sim.Lumens() == startLumens); // Zero idle money generated while no wave is active!

    // Stepping past the 12.0s countdown auto-starts Wave 1!
    for (int t = 0; t < 500; ++t) {
        sim.StepTick(1.0f / 60.0f);
    }
    CHECK(sim.WaveActive());

    // 2. MoveConstruct validates bounds & updates position
    int mirId = sim.SelectedConstructId();
    REQUIRE(mirId > 0);
    CHECK_FALSE(sim.MoveConstruct(mirId, glm::vec2(0.0f, 0.0f))); // Too close to Solar Heart
    CHECK(sim.MoveConstruct(mirId, glm::vec2(24.0f, -18.0f)));
    CHECK(glm::length(sim.FindConstruct(mirId)->posXZ - glm::vec2(24.0f, -18.0f)) < 1e-4f);

    // 3. Pentaprism (DispersionPrism Path C Tier 3) splits White light into 5 beams!
    HelioclastSim sb;
    sb.Initialize(0, true);
    sb.ClearArenaConstructs();
    sb.SetSunAngleDeg(0.0f);
    int pId = sb.PlaceConstruct(ConstructKind::DispersionPrism, glm::vec2(0.0f, 0.0f), 0.0f); // center blocked
    CHECK(pId < 0);
    pId = sb.PlaceConstruct(ConstructKind::DispersionPrism, glm::vec2(-20.0f, 0.0f), 0.0f);
    REQUIRE(pId > 0);
    for (int i = 0; i < 3; ++i) CHECK(sb.UpgradeConstruct(pId, 2));
    bool hasYellow = false, hasCyan = false;
    for (const auto& b : sb.Beams()) {
        if (b.spectrum == SpecYellow) hasYellow = true;
        if (b.spectrum == SpecCyan) hasCyan = true;
    }
    CHECK(hasYellow);
    CHECK(hasCyan);
}

TEST_CASE("HELIOCLAST A* Corridor Pathfinding, Capped AI Commander, Evolutionary Arena & Synergy Relics") {
    using namespace primordia::helioclast;

    // 1. A* Corridor Pathfinding steers around high-threat beam while staying inside lane corridor & reaching Heart
    std::vector<glm::vec2> spine = {{-50.0f, 0.0f}, {-25.0f, 0.0f}, {0.0f, 0.0f}};
    std::vector<BeamSegment> beams = {
        BeamSegment{{-25.0f, -6.0f}, {-25.0f, 6.0f}, SpecRed, 55.0f, 1.0f, 1, 1}
    };
    HelioThreatGrid grid;
    grid.Rebuild(beams, {}, 58.0f);
    auto path = grid.FindCorridorPathAStar({-50.0f, 0.0f}, spine, 0.90f, 11.5f);
    REQUIRE(!path.empty());
    CHECK(glm::length(path.back()) < 1e-3f); // Reaches Solar Heart (0,0)

    // 2. Fair AI Wave Commander: adapts to Red-dominant beams, caps counter <= 30%, and enables Mercy when Heart < 60%
    HelioWaveCommander cmd;
    cmd.Analyze(beams, 1.0f);
    CHECK(cmd.DominantSpectrum() == SpecRed);
    CHECK(cmd.Telemetry().counterPct <= 30);
    CHECK_FALSE(cmd.Telemetry().mercyActive);

    cmd.Analyze(beams, 0.45f);
    CHECK(cmd.Telemetry().mercyActive);
    CHECK(cmd.Telemetry().counterPct <= 15);
    CHECK(cmd.Telemetry().bountyMult > 1.05f);

    // 3. Evolutionary AI Arena Generator produces valid multi-lane arena with high fitness
    auto arena = GenerateAIEvolvedArena(42u);
    CHECK(arena.lanes.size() >= 2u);
    CHECK(arena.minLaneLength >= 55.0f);
    CHECK(arena.fitnessScore >= 70);

    // 4. GenerateAIArena + Synergy Relics work cleanly in HelioclastSim
    HelioclastSim sim;
    sim.GenerateAIArena(77u, false);
    CHECK(sim.IsAIArena());
    CHECK(sim.ArenaFitnessScore() >= 70);
}

TEST_CASE("PRIMORDIA Utility-AI Tribe & Evolutionary AI Island Architect") {
    // 1. Evolutionary AI Island Generator produces valid NaN-free island with high fitness
    sim::IslandFitnessReport rep;
    auto hf = sim::GenerateAIEvolvedIsland(sim::IslandAIStyle::Balanced, 42ULL, rep, 128);
    CHECK(hf.stats.nanCount == 0u);
    CHECK(rep.overallScore >= 65);
    CHECK(rep.candidatesEvaluated == 8);

    // 2. Utility-AI Villagers switch to FleeDanger when unsafe and RepairVillage when safe & damaged
    game::VillagerSystem vs;
    vs.InitializeFromIsland(hf);
    uint32_t walkBits[128]{};
    std::vector<float> hps(hf.stats.villages.size(), 75.0f);
    std::vector<bool> safeFalse(hf.stats.villages.size(), false);
    vs.StepTick(0.1f, hf, walkBits, hps, safeFalse);
    bool sawFlee = false;
    for (const auto& a : vs.Agents()) {
        if (a.role == game::AgentRole::Settler && a.aiAction == game::UtilityAction::FleeDanger) {
            sawFlee = true;
            break;
        }
    }
    CHECK(sawFlee);

    std::vector<bool> safeTrue(hf.stats.villages.size(), true);
    auto res = vs.StepTick(0.1f, hf, walkBits, hps, safeTrue);
    bool sawRepair = false;
    for (const auto& a : vs.Agents()) {
        if (a.role == game::AgentRole::Settler && a.aiAction == game::UtilityAction::RepairVillage) {
            sawRepair = true;
            break;
        }
    }
    CHECK(sawRepair);
    REQUIRE(!res.villageRepairHp.empty());
    CHECK(res.villageRepairHp[0] > 0.0f);
}

TEST_CASE("HELIOCLAST Grand Arena Scale, TD Placement Legality & Hydra Regeneration") {
    using namespace primordia::helioclast;

    CHECK(HelioclastSim::kArenaRadius >= 80.0f);

    for (int a = 0; a < 3; ++a) {
        HelioclastSim sim;
        sim.Initialize(a, false);
        for (const auto& c : sim.Constructs()) {
            CHECK(sim.CanPlaceAt(c.posXZ, c.id));
        }
        REQUIRE(!sim.Lanes().empty());
        REQUIRE(sim.Lanes()[0].size() >= 2u);
        CHECK(sim.CheckPlacement({0.0f, 0.0f}) == PlacementStatus::TooCloseToHeart);
        CHECK(sim.CheckPlacement(sim.Lanes()[0][0]) == PlacementStatus::OnSpawnPortal);
        glm::vec2 laneMid = 0.5f * (sim.Lanes()[0][0] + sim.Lanes()[0][1]);
        CHECK(sim.CheckPlacement(laneMid) == PlacementStatus::OnEnemyPath);
        if (!sim.TacticalPadsXZ().empty()) {
            CHECK(sim.CheckPlacement(sim.TacticalPadsXZ()[0]) == PlacementStatus::Valid);
        }
    }

    HelioclastSim aiSim;
    aiSim.GenerateAIArena(42u, false);
    for (const auto& c : aiSim.Constructs()) {
        CHECK(aiSim.CanPlaceAt(c.posXZ, c.id));
    }
    if (!aiSim.ArenaPillarsXZ().empty()) {
        CHECK(aiSim.CheckPlacement(aiSim.ArenaPillarsXZ()[0]) == PlacementStatus::OnPillar);
    }

    // Undefended enemies must progress monotonically down the road and damage the Solar Heart in BOTH Campaign & Sandbox!
    HelioclastSim mSim;
    mSim.Initialize(0, false);
    mSim.ClearArenaConstructs();
    CHECK(mSim.StartNextWave());
    for (int t = 0; t < 900; ++t) { // 15.0s -> plenty of time to walk ~85m and breach the Solar Heart
        mSim.StepTick(1.0f / 60.0f);
    }
    CHECK(mSim.HeartHp() < 100.0f);

    HelioclastSim sbLeak;
    sbLeak.Initialize(0, true);
    sbLeak.ClearArenaConstructs();
    CHECK(sbLeak.StartNextWave());
    bool sawSandboxDmg = false;
    for (int t = 0; t < 900; ++t) {
        sbLeak.StepTick(1.0f / 60.0f);
        if (sbLeak.HeartHp() < 100.0f) sawSandboxDmg = true;
    }
    CHECK(sawSandboxDmg);
    CHECK(sbLeak.Mode() == HelioMode::Playing); // Sandbox auto-restores instead of Game Over
}
