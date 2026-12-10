#include "helioclast/OpticalSolver.hpp"

#include <algorithm>
#include <cmath>
#include <queue>

namespace primordia::helioclast {

namespace {

struct PendingRay {
    glm::vec2 origin;
    glm::vec2 dir;
    uint8_t spectrum = SpecWhite;
    float power = 10.0f;
    float width = 0.75f;
    int depth = 0;
    int ignoreConstructId = -1;
    uint64_t visitedMask = 0ULL;
};

bool RayCircleIntersect(
    const glm::vec2& ro,
    const glm::vec2& rd,
    const glm::vec2& center,
    float radius,
    float& outT) noexcept {
    glm::vec2 oc = ro - center;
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

bool SegmentIntersect2D(
    const glm::vec2& a0, const glm::vec2& a1,
    const glm::vec2& b0, const glm::vec2& b1,
    glm::vec2& outPt) noexcept {
    glm::vec2 r = a1 - a0;
    glm::vec2 s = b1 - b0;
    float rxs = r.x * s.y - r.y * s.x;
    if (std::abs(rxs) < 1e-4f) return false;
    glm::vec2 qp = b0 - a0;
    float t = (qp.x * s.y - qp.y * s.x) / rxs;
    float u = (qp.x * r.y - qp.y * r.x) / rxs;
    // World-space 1.0m endpoint padding (eliminates 6m reaction dead zones on long arena-crossing beams!)
    const float epsA = std::min(0.45f, 1.0f / std::max(glm::length(r), 1.0f));
    const float epsB = std::min(0.45f, 1.0f / std::max(glm::length(s), 1.0f));
    if (t > epsA && t < (1.0f - epsA) && u > epsB && u < (1.0f - epsB)) {
        outPt = a0 + r * t;
        return true;
    }
    return false;
}

} // namespace

glm::vec3 SpectrumToColor(uint8_t mask) noexcept {
    switch (mask & 7u) {
        case SpecRed:     return {1.00f, 0.16f, 0.10f};
        case SpecGreen:   return {0.14f, 1.00f, 0.36f};
        case SpecBlue:    return {0.14f, 0.56f, 1.00f};
        case SpecYellow:  return {1.00f, 0.84f, 0.14f};
        case SpecMagenta: return {1.00f, 0.22f, 0.94f};
        case SpecCyan:    return {0.14f, 0.96f, 1.00f};
        default:          return {1.00f, 0.95f, 0.86f};
    }
}

const char* SpectrumName(uint8_t mask) noexcept {
    switch (mask & 7u) {
        case SpecRed:     return "Red IR";
        case SpecGreen:   return "Green Harmonic";
        case SpecBlue:    return "Blue UV";
        case SpecYellow:  return "Solar Gold";
        case SpecMagenta: return "Plasma Violet";
        case SpecCyan:    return "Cryo Cyan";
        default:          return "White Apex";
    }
}

const char* ConstructName(ConstructKind kind) noexcept {
    switch (kind) {
        case ConstructKind::HeliostatMirror:  return "Heliostat Mirror";
        case ConstructKind::DispersionPrism:  return "Dispersion Prism";
        case ConstructKind::FresnelCondenser: return "Fresnel Condenser";
        case ConstructKind::PhotoCollector:   return "Solar Collector";
        case ConstructKind::DiffractionAmp:   return "Diffraction Amp";
        case ConstructKind::ApexSingularity:  return "Apex Singularity";
        default:                              return "Construct";
    }
}

const char* ConstructSummary(ConstructKind kind) noexcept {
    switch (kind) {
        case ConstructKind::HeliostatMirror:  return "Reflects lasers & auto-tracks enemies (Path B)";
        case ConstructKind::DispersionPrism:  return "Splits White light into R/G/B or 5-beam Pentaprism";
        case ConstructKind::FresnelCondenser: return "Merges incoming beams into a superheated White lance";
        case ConstructKind::PhotoCollector:   return "Generates Lumens/sec & buffs nearby towers (Path B)";
        case ConstructKind::DiffractionAmp:   return "Fans any laser into 3, 5, or 7 wide-arc beams";
        case ConstructKind::ApexSingularity:  return "Gravity well pulling enemies + rotating tri/hex lances";
        default:                              return "";
    }
}

const char* UpgradePathName(ConstructKind kind, int path) noexcept {
    int p = std::clamp(path, 0, 2);
    switch (kind) {
        case ConstructKind::HeliostatMirror: {
            static constexpr const char* k[3] = {"Radiant Wattage", "Auto-Tracking Servo", "Half-Silver Splitter"};
            return k[p];
        }
        case ConstructKind::DispersionPrism: {
            static constexpr const char* k[3] = {"Chromatic Output", "Refraction Nova", "Pentaprism Split"};
            return k[p];
        }
        case ConstructKind::FresnelCondenser: {
            static constexpr const char* k[3] = {"Apex Convergence", "Solar Mortar", "Wide Aperture"};
            return k[p];
        }
        case ConstructKind::PhotoCollector: {
            static constexpr const char* k[3] = {"Solar Yield & Interest", "Overclock Aura", "Pass-Through Lens"};
            return k[p];
        }
        case ConstructKind::DiffractionAmp: {
            static constexpr const char* k[3] = {"Arc Chain Voltage", "Amplified Pulse", "Multi-Fan Array"};
            return k[p];
        }
        case ConstructKind::ApexSingularity: {
            static constexpr const char* k[3] = {"Quasar Output", "Event Horizon", "Hex-Vortex Spin"};
            return k[p];
        }
        default: return "Upgrade";
    }
}

const char* UpgradePathDesc(ConstructKind kind, int path) noexcept {
    int p = std::clamp(path, 0, 2);
    switch (kind) {
        case ConstructKind::HeliostatMirror: {
            static constexpr const char* k[3] = {
                "+26% beam damage & wider shaft per tier",
                "T1+: Auto-aims reflected beam onto enemies!",
                "T2+: Lets pass-through beam continue; T4+: Tri-split!"
            };
            return k[p];
        }
        case ConstructKind::DispersionPrism: {
            static constexpr const char* k[3] = {
                "+28% spectral beam power per tier",
                "Periodic AoE prismatic pulse damages & slows nearby foes",
                "T3+: Pentaprism splits White into 5 spectral beams!"
            };
            return k[p];
        }
        case ConstructKind::FresnelCondenser: {
            static constexpr const char* k[3] = {
                "Boosts combined beam output multiplier up to 3.6x",
                "Fires periodic solar mortar blasts at strong enemies",
                "Expands beam capture radius & output beam thickness"
            };
            return k[p];
        }
        case ConstructKind::PhotoCollector: {
            static constexpr const char* k[3] = {
                "+25% Lumens/s & +6% wave-clear interest per tier",
                "Grants +20%/tier damage aura to all towers within 18m",
                "Allows beams to pass cleanly through to chain collectors"
            };
            return k[p];
        }
        case ConstructKind::DiffractionAmp: {
            static constexpr const char* k[3] = {
                "+24% power + lightning chain arcs between enemies",
                "Periodic harmonic shockwaves boost nearby reactions",
                "T2: 5-beam fan! T4: 7-beam wide-spectrum wall!"
            };
            return k[p];
        }
        case ConstructKind::ApexSingularity: {
            static constexpr const char* k[3] = {
                "+32% rotating lance damage per tier",
                "Stronger gravity pull + crushing singularity ticks",
                "Faster spin; T3+: 6-lance Hex-Quasar emission!"
            };
            return k[p];
        }
        default: return "";
    }
}

const char* UpgradeTierName(ConstructKind /*kind*/, int path, int tier) noexcept {
    int t = std::clamp(tier, 1, 5);
    static constexpr const char* kNames[3][5] = {
        {"Focused Polish", "Solar Amplifier", "Coherent Lance", "Superheated Core", "Helios Overlord"},
        {"Servo Gimbal", "Smart Tracking", "Flux Overclock", "Pulse Matrix", "Astral Sovereign"},
        {"Wide Lens", "Dual Split", "Spectral Array", "Grand Aperture", "Infinity Prism"}
    };
    return kNames[std::clamp(path, 0, 2)][t - 1];
}

void OpticalSolver::Solve(
    const std::vector<SolarEmitter>& emitters,
    std::vector<OpticalConstruct>& constructs,
    float arenaRadius,
    std::vector<BeamSegment>& outBeams,
    std::vector<BeamReaction>& outReactions) const {
    outBeams.clear();
    outReactions.clear();

    for (auto& c : constructs) {
        c.incomingPower = 0.0f;
        c.incomingMask = SpecNone;
    }

    std::queue<PendingRay> q;
    for (const auto& e : emitters) {
        glm::vec2 d = glm::length(e.dirXZ) > 1e-4f ? glm::normalize(e.dirXZ) : glm::vec2(0.0f, 1.0f);
        q.push(PendingRay{e.posXZ, d, e.spectrum, e.power, e.width, 0, -1, 0ULL});
    }

    // Apex Singularities autonomously emit 3 rotating multi-spectrum lances (6 at Path C Tier 3+)
    for (size_t ci = 0; ci < constructs.size(); ++ci) {
        const auto& c = constructs[ci];
        if (c.kind == ConstructKind::ApexSingularity) {
            float baseP = (19.0f + static_cast<float>(c.pathTier[0]) * 7.0f) * c.auraPowerMult;
            const bool hexMode = (c.pathTier[2] >= 3);
            const int count = hexMode ? 6 : 3;
            static constexpr uint8_t kSpecs3[3] = {SpecRed, SpecGreen, SpecBlue};
            static constexpr uint8_t kSpecs6[6] = {SpecRed, SpecYellow, SpecGreen, SpecCyan, SpecBlue, SpecMagenta};
            uint64_t selfBit = (ci < 64u) ? (1ULL << ci) : 0ULL;
            for (int k = 0; k < count; ++k) {
                float ang = c.yawRad + static_cast<float>(k) * (6.2831853f / static_cast<float>(count));
                glm::vec2 d(std::cos(ang), std::sin(ang));
                uint8_t sp = hexMode ? kSpecs6[k] : kSpecs3[k];
                q.push(PendingRay{c.posXZ, d, sp, baseP, 0.94f, 1, c.id, selfBit});
            }
        }
    }

    std::vector<float> condenserFiredPower(constructs.size(), 0.0f);
    std::vector<uint8_t> condenserFiredMask(constructs.size(), SpecNone);

    auto traceQueue = [&]() {
        while (!q.empty() && static_cast<int>(outBeams.size()) < kMaxBeams) {
            PendingRay ray = q.front();
            q.pop();
            if (ray.depth > kMaxBounceDepth || ray.power < 1.0f) continue;

            // Intersect arena circular rim
            float maxT = arenaRadius * 2.2f;
            float b = glm::dot(ray.origin, ray.dir);
            float c = glm::dot(ray.origin, ray.origin) - arenaRadius * arenaRadius;
            if (c >= 0.0f && b >= 0.0f) continue; // Outside rim pointing outward
            float disc = b * b - c;
            if (disc >= 0.0f) {
                float tRim = -b + std::sqrt(disc);
                if (tRim > 0.1f) maxT = std::min(maxT, tRim);
            }

            int hitIdx = -1;
            float bestT = maxT;
            for (size_t i = 0; i < constructs.size(); ++i) {
                if (constructs[i].id == ray.ignoreConstructId) continue;
                float hitRad = constructs[i].radius;
                if (constructs[i].kind == ConstructKind::FresnelCondenser) {
                    hitRad += static_cast<float>(constructs[i].pathTier[2]) * 0.45f;
                }
                float t = 0.0f;
                if (RayCircleIntersect(ray.origin, ray.dir, constructs[i].posXZ, hitRad, t)) {
                    if (t < bestT) {
                        bestT = t;
                        hitIdx = static_cast<int>(i);
                    }
                }
            }

            // Snap incoming beam cleanly to the construct optical core (eliminates 2.6-4.85m visual & hitbox gap!)
            glm::vec2 endPt = (hitIdx >= 0) ? constructs[static_cast<size_t>(hitIdx)].posXZ : (ray.origin + ray.dir * bestT);
            int hitCid = (hitIdx >= 0) ? constructs[static_cast<size_t>(hitIdx)].id : -1;
            outBeams.push_back(BeamSegment{
                ray.origin, endPt, ray.spectrum, ray.power, ray.width, ray.depth, ray.ignoreConstructId, hitCid
            });

            if (hitIdx < 0) continue;
            auto& hit = constructs[static_cast<size_t>(hitIdx)];
            hit.incomingPower += ray.power;
            hit.incomingMask |= ray.spectrum;

            // Prevent infinite 2-mirror ping-pong loops & kMaxBeams starvation while preserving real bounce chains!
            const uint64_t hitBit = (hitIdx < 64) ? (1ULL << static_cast<unsigned>(hitIdx)) : 0ULL;
            if (hitBit != 0ULL && (ray.visitedMask & hitBit) != 0ULL) continue;
            const uint64_t nextMask = ray.visitedMask | hitBit;

            if (ray.depth >= kMaxBounceDepth) continue;

            float pathA = static_cast<float>(hit.pathTier[0]);
            float pathC = static_cast<float>(hit.pathTier[2]);
            float gain = (1.0f + pathA * 0.26f) * hit.auraPowerMult;

            if (hit.kind == ConstructKind::HeliostatMirror) {
                glm::vec2 n(std::cos(hit.yawRad), std::sin(hit.yawRad));
                if (glm::dot(ray.dir, n) > 0.0f) n = -n;
                glm::vec2 refl = glm::normalize(ray.dir - 2.0f * glm::dot(ray.dir, n) * n);
                float bounceDamp = (ray.depth >= 3) ? 0.88f : 1.0f;
                float outPow = std::min(ray.power * (1.02f + pathA * 0.24f) * hit.auraPowerMult * bounceDamp, 280.0f);
                float outW = std::min(ray.width * (1.0f + pathA * 0.06f + pathC * 0.08f), 2.4f);
                q.push(PendingRay{hit.posXZ, refl, ray.spectrum, outPow, outW, ray.depth + 1, hit.id, nextMask});

                // Path C Tier 2+: Half-Silvered Splitter lets a pass-through beam continue!
                if (hit.pathTier[2] >= 2) {
                    q.push(PendingRay{hit.posXZ, ray.dir, ray.spectrum, outPow * 0.68f, std::min(outW * 0.85f, 2.4f), ray.depth + 1, hit.id, nextMask});
                }
                // Path C Tier 4+: Adds flanking reflected beam
                if (hit.pathTier[2] >= 4) {
                    float a = std::atan2(refl.y, refl.x) + 0.22f;
                    glm::vec2 refl2(std::cos(a), std::sin(a));
                    q.push(PendingRay{hit.posXZ, refl2, ray.spectrum, outPow * 0.65f, std::min(outW * 0.85f, 2.4f), ray.depth + 1, hit.id, nextMask});
                }
            } else if (hit.kind == ConstructKind::DispersionPrism) {
                if ((ray.spectrum & SpecWhite) == SpecWhite) {
                    if (hit.pathTier[2] >= 3) {
                        // Pentaprism (T3+) -> T4 & T5 boost beam wattage, width & spectral spread!
                        float pentaBoost = 1.0f + std::max(0.0f, pathC - 3.0f) * 0.22f;
                        float spreadScale = 1.0f + std::max(0.0f, pathC - 3.0f) * 0.14f;
                        static constexpr float kOff5[5] = {-0.38f, -0.19f, 0.0f, 0.19f, 0.38f};
                        static constexpr uint8_t kCol5[5] = {SpecRed, SpecYellow, SpecGreen, SpecCyan, SpecBlue};
                        float outW = std::min(ray.width * (0.85f + std::max(0.0f, pathC - 3.0f) * 0.10f), 2.4f);
                        for (int k = 0; k < 5; ++k) {
                            float a = hit.yawRad + kOff5[k] * spreadScale;
                            glm::vec2 d(std::cos(a), std::sin(a));
                            q.push(PendingRay{hit.posXZ, d, kCol5[k], std::min(ray.power * 0.64f * gain * pentaBoost, 280.0f), outW, ray.depth + 1, hit.id, nextMask});
                        }
                    } else {
                        // Snell's Law RGB Chromatic Dispersion
                        static constexpr float kOffsets[3] = {-0.30f, 0.0f, 0.30f};
                        static constexpr uint8_t kCols[3]  = {SpecRed, SpecGreen, SpecBlue};
                        float outW = std::min(ray.width * 0.88f, 2.4f);
                        for (int k = 0; k < 3; ++k) {
                            float a = hit.yawRad + kOffsets[k] * (1.0f + pathC * 0.12f);
                            glm::vec2 d(std::cos(a), std::sin(a));
                            q.push(PendingRay{hit.posXZ, d, kCols[k], std::min(ray.power * 0.74f * gain, 280.0f), outW, ray.depth + 1, hit.id, nextMask});
                        }
                    }
                } else if (ray.spectrum == SpecYellow || ray.spectrum == SpecMagenta || ray.spectrum == SpecCyan) {
                    // Split 2-bit composite beams into their two primary wavelengths!
                    uint8_t cA = (ray.spectrum == SpecCyan) ? SpecGreen : SpecRed;
                    uint8_t cB = (ray.spectrum == SpecYellow) ? SpecGreen : SpecBlue;
                    float spread = 0.24f * (1.0f + pathC * 0.12f);
                    float outW = std::min(ray.width * 0.90f, 2.4f);
                    glm::vec2 dA(std::cos(hit.yawRad - spread), std::sin(hit.yawRad - spread));
                    glm::vec2 dB(std::cos(hit.yawRad + spread), std::sin(hit.yawRad + spread));
                    q.push(PendingRay{hit.posXZ, dA, cA, std::min(ray.power * 0.82f * gain, 280.0f), outW, ray.depth + 1, hit.id, nextMask});
                    q.push(PendingRay{hit.posXZ, dB, cB, std::min(ray.power * 0.82f * gain, 280.0f), outW, ray.depth + 1, hit.id, nextMask});
                } else {
                    glm::vec2 d(std::cos(hit.yawRad), std::sin(hit.yawRad));
                    q.push(PendingRay{hit.posXZ, d, ray.spectrum, std::min(ray.power * 1.20f * gain, 280.0f), std::min(ray.width, 2.4f), ray.depth + 1, hit.id, nextMask});
                }
            } else if (hit.kind == ConstructKind::DiffractionAmp) {
                int halfCount = (hit.pathTier[2] >= 4) ? 3 : ((hit.pathTier[2] >= 2) ? 2 : 1);
                float spread = 0.22f + pathC * 0.03f;
                float outW = std::min(ray.width * 1.08f, 2.4f);
                for (int k = -halfCount; k <= halfCount; ++k) {
                    float a = hit.yawRad + static_cast<float>(k) * spread;
                    glm::vec2 d(std::cos(a), std::sin(a));
                    q.push(PendingRay{hit.posXZ, d, ray.spectrum, std::min(ray.power * 0.62f * gain, 280.0f), outW, ray.depth + 1, hit.id, nextMask});
                }
            } else if (hit.kind == ConstructKind::PhotoCollector) {
                if (hit.pathTier[2] >= 1) {
                    float passScale = 0.55f + static_cast<float>(hit.pathTier[2]) * 0.10f;
                    q.push(PendingRay{hit.posXZ, ray.dir, ray.spectrum, std::min(ray.power * passScale, 280.0f), std::min(ray.width * 0.80f, 2.4f), ray.depth + 1, hit.id, nextMask});
                }
            } else if (hit.kind == ConstructKind::FresnelCondenser) {
                // Handled in multi-pass recombination loop below once incoming beams accumulate!
            }
        }
    };

    traceQueue();

    // Multi-Pass Recombination for Chained Fresnel Condensers (supports upstream condenser merging cleanly!)
    for (int pass = 0; pass < 4; ++pass) {
        bool firedAny = false;
        for (size_t i = 0; i < constructs.size(); ++i) {
            auto& c = constructs[i];
            if (c.kind != ConstructKind::FresnelCondenser || c.incomingPower <= 0.5f) continue;
            bool powerGrew = (c.incomingPower > condenserFiredPower[i] + 0.5f) || (c.incomingMask != condenserFiredMask[i]);
            if (!powerGrew) continue;
            // Remove previous weaker segment emitted by this condenser if upstream power arrived in a later pass
            if (condenserFiredPower[i] > 0.0f) {
                outBeams.erase(
                    std::remove_if(outBeams.begin(), outBeams.end(),
                        [&](const BeamSegment& bs) { return bs.sourceConstructId == c.id; }),
                    outBeams.end());
            }
            condenserFiredPower[i] = c.incomingPower;
            condenserFiredMask[i] = c.incomingMask;
            firedAny = true;
            glm::vec2 d(std::cos(c.yawRad), std::sin(c.yawRad));
            float amp = (1.55f + static_cast<float>(c.pathTier[0]) * 0.42f) * c.auraPowerMult;
            float w = std::min(1.10f + static_cast<float>(c.pathTier[2]) * 0.18f, 2.5f);
            uint64_t selfBit = (i < 64u) ? (1ULL << i) : 0ULL;
            q.push(PendingRay{c.posXZ, d, c.incomingMask, std::min(c.incomingPower * amp, 320.0f), w, std::min(pass + 1, kMaxBounceDepth - 1), c.id, selfBit});
        }
        if (!firedAny) break;
        traceQueue();
    }

    // Cross-Beam Elemental Reaction Solver (Red+Blue Thermal-Shock, Red+Green Melt, Green+Blue Shatter)
    for (size_t i = 0; i < outBeams.size(); ++i) {
        for (size_t j = i + 1; j < outBeams.size(); ++j) {
            const auto& a = outBeams[i];
            const auto& b = outBeams[j];
            if (a.sourceConstructId >= 0 && a.sourceConstructId == b.sourceConstructId) continue;

            uint8_t sa = a.spectrum & 7u;
            uint8_t sb = b.spectrum & 7u;
            if (sa == SpecNone || sb == SpecNone || sa == sb) continue;
            if (sa == SpecWhite && sb == SpecWhite) continue;

            int reactKind = -1;
            if (sa == SpecWhite || sb == SpecWhite) {
                // White + Primary/Composite produces distinct Alchemy (Cyan G|B -> Cryo Shatter, Magenta R|B -> Thermal-Shock!)
                uint8_t prim = (sa == SpecWhite) ? sb : sa;
                if (prim == SpecCyan) reactKind = 2;                             // White + Cyan (G+B) -> Cryo Shatter
                else if (prim == SpecYellow) reactKind = 1;                      // White + Yellow (R+G) -> Harmonic Melt
                else if ((prim & SpecRed) && (prim & SpecBlue)) reactKind = 0;   // White + Magenta -> Thermal-Shock
                else if ((prim & SpecBlue) && !(prim & SpecRed)) reactKind = 0;  // White + Blue -> Thermal-Shock
                else if ((prim & SpecRed) && !(prim & SpecBlue)) reactKind = 1;  // White + Red -> Harmonic Melt
                else reactKind = 2;                                              // White + Green -> Cryo Shatter
            } else {
                bool rPlusB = (((sa & SpecRed) && (sb & SpecBlue)) || ((sb & SpecRed) && (sa & SpecBlue)));
                bool rPlusG = (((sa & SpecRed) && (sb & SpecGreen)) || ((sb & SpecRed) && (sa & SpecGreen)));
                bool gPlusB = (((sa & SpecGreen) && (sb & SpecBlue)) || ((sb & SpecGreen) && (sa & SpecBlue)));
                if (rPlusB) reactKind = 0;      // Thermal-Shock!
                else if (rPlusG) reactKind = 1; // Harmonic Melt
                else if (gPlusB) reactKind = 2; // Cryo Shatter
            }
            if (reactKind < 0) continue;

            glm::vec2 hitPt(0.0f);
            if (SegmentIntersect2D(a.startXZ, a.endXZ, b.startXZ, b.endXZ, hitPt)) {
                const float rPower = (a.power + b.power) * 0.65f;
                bool duplicate = false;
                for (auto& ex : outReactions) {
                    if (ex.kind == reactKind && glm::length(ex.posXZ - hitPt) < 2.5f) {
                        if (rPower > ex.power) {
                            ex.power = rPower;
                            ex.sourceA = a.sourceConstructId;
                            ex.sourceB = b.sourceConstructId;
                        }
                        duplicate = true;
                        break;
                    }
                }
                if (duplicate) continue;
                BeamReaction cand{hitPt, reactKind, rPower, a.sourceConstructId, b.sourceConstructId};
                if (outReactions.size() < 24u) {
                    outReactions.push_back(cand);
                } else {
                    // Preserve strongest 24 reactions so late Fresnel Condenser beams are never starved!
                    auto minIt = std::min_element(outReactions.begin(), outReactions.end(),
                        [](const BeamReaction& lhs, const BeamReaction& rhs) { return lhs.power < rhs.power; });
                    if (minIt != outReactions.end() && cand.power > minIt->power) {
                        *minIt = cand;
                    }
                }
            }
        }
    }
}

} // namespace primordia::helioclast
