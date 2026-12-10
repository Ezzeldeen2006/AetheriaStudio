#include "helioclast/HelioAI.hpp"

#include <algorithm>
#include <cmath>
#include <queue>

namespace primordia::helioclast {

namespace {

constexpr float kPi = 3.14159265f;

float DistToSeg2D(glm::vec2 p, glm::vec2 a, glm::vec2 b) noexcept {
    glm::vec2 ab = b - a;
    float l2 = glm::dot(ab, ab);
    if (l2 < 1e-6f) return glm::length(p - a);
    float t = std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

float DistToPolyline2D(glm::vec2 p, const std::vector<glm::vec2>& poly) noexcept {
    if (poly.empty()) return 0.0f;
    if (poly.size() == 1) return glm::length(p - poly[0]);
    float best = 1e9f;
    for (size_t i = 0; i + 1 < poly.size(); ++i) {
        best = std::min(best, DistToSeg2D(p, poly[i], poly[i + 1]));
    }
    return best;
}

uint32_t NextRng(uint32_t& s) noexcept {
    s ^= s << 13u;
    s ^= s >> 17u;
    s ^= s << 5u;
    return s;
}

float RandRange(uint32_t& s, float lo, float hi) noexcept {
    float u = static_cast<float>(NextRng(s) & 0x00FFFFFFu) * (1.0f / 16777216.0f);
    return lo + (hi - lo) * u;
}

} // namespace

void HelioThreatGrid::Rebuild(
    const std::vector<BeamSegment>& beams,
    const std::vector<BeamReaction>& reactions,
    float arenaRadius) {
    arenaRadius_ = std::max(arenaRadius, 10.0f);
    cells_.fill(0.0f);

    for (int gz = 0; gz < kRes; ++gz) {
        for (int gx = 0; gx < kRes; ++gx) {
            glm::vec2 wp = CellWorldCenter(gx, gz);
            float threat = 0.0f;
            for (const auto& b : beams) {
                float d = DistToSeg2D(wp, b.startXZ, b.endXZ);
                if (d < 4.5f) {
                    float falloff = 1.0f - (d / 4.5f);
                    threat += falloff * std::clamp(b.power / 26.0f, 0.25f, 1.4f);
                }
            }
            for (const auto& rx : reactions) {
                float d = glm::length(wp - rx.posXZ);
                if (d < 10.5f) {
                    float falloff = 1.0f - (d / 10.5f);
                    threat += falloff * 1.15f;
                }
            }
            cells_[gz * kRes + gx] = std::clamp(threat * 0.45f, 0.0f, 1.0f);
        }
    }
}

float HelioThreatGrid::ThreatAt(int gx, int gz) const noexcept {
    if (gx < 0 || gx >= kRes || gz < 0 || gz >= kRes) return 1.0f;
    return cells_[gz * kRes + gx];
}

float HelioThreatGrid::ThreatAtWorld(glm::vec2 posXZ) const noexcept {
    float cellSize = (2.0f * arenaRadius_) / static_cast<float>(kRes);
    float fx = ((posXZ.x + arenaRadius_) / cellSize) - 0.5f;
    float fz = ((posXZ.y + arenaRadius_) / cellSize) - 0.5f;
    int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, kRes - 1);
    int z0 = std::clamp(static_cast<int>(std::floor(fz)), 0, kRes - 1);
    int x1 = std::min(x0 + 1, kRes - 1);
    int z1 = std::min(z0 + 1, kRes - 1);
    float tx = std::clamp(fx - static_cast<float>(x0), 0.0f, 1.0f);
    float tz = std::clamp(fz - static_cast<float>(z0), 0.0f, 1.0f);
    float v00 = cells_[z0 * kRes + x0];
    float v10 = cells_[z0 * kRes + x1];
    float v01 = cells_[z1 * kRes + x0];
    float v11 = cells_[z1 * kRes + x1];
    float top = v00 + (v10 - v00) * tx;
    float bot = v01 + (v11 - v01) * tx;
    return top + (bot - top) * tz;
}

glm::vec2 HelioThreatGrid::CellWorldCenter(int gx, int gz) const noexcept {
    float cellSize = (2.0f * arenaRadius_) / static_cast<float>(kRes);
    float x = -arenaRadius_ + (static_cast<float>(gx) + 0.5f) * cellSize;
    float z = -arenaRadius_ + (static_cast<float>(gz) + 0.5f) * cellSize;
    return {x, z};
}

std::vector<glm::vec2> HelioThreatGrid::FindCorridorPathAStar(
    glm::vec2 startXZ,
    const std::vector<glm::vec2>& laneSpine,
    float avoidanceWeight,
    float corridorHalfWidth) const {
    const float cellSize = (2.0f * arenaRadius_) / static_cast<float>(kRes);

    // Tight walled-road mode: guaranteed forward-only monotonic progression along laneSpine
    // with smooth lateral threat-avoidance strictly inside [-corridorHalfWidth, +corridorHalfWidth]!
    if (!laneSpine.empty() && laneSpine.size() >= 2 && corridorHalfWidth <= 3.5f) {
        size_t bestSeg = 0;
        float bestDist = 1e9f;
        float bestT = 0.0f;
        for (size_t i = 0; i + 1 < laneSpine.size(); ++i) {
            glm::vec2 a = laneSpine[i], b = laneSpine[i + 1];
            glm::vec2 ab = b - a;
            float l2 = glm::dot(ab, ab);
            float t = (l2 > 1e-6f) ? std::clamp(glm::dot(startXZ - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
            float d = glm::length(startXZ - (a + ab * t));
            if (d < bestDist) {
                bestDist = d;
                bestSeg = i;
                bestT = t;
            }
        }

        std::vector<glm::vec2> roadPath;
        float maxLat = std::max(0.0f, corridorHalfWidth - 0.35f) * std::clamp(avoidanceWeight, 0.0f, 1.0f);
        auto pickBestOffset = [&](glm::vec2 basePt, glm::vec2 perp) -> glm::vec2 {
            if (maxLat < 0.25f) return basePt;
            float bestCost = 1e9f;
            glm::vec2 bestPt = basePt;
            const float offsets[3] = {0.0f, -maxLat, maxLat};
            for (float off : offsets) {
                glm::vec2 cand = basePt + perp * off;
                float cost = ThreatAtWorld(cand) * 3.0f + std::abs(off) * 0.05f;
                if (cost < bestCost) {
                    bestCost = cost;
                    bestPt = cand;
                }
            }
            return bestPt;
        };

        for (size_t i = bestSeg; i + 1 < laneSpine.size(); ++i) {
            glm::vec2 a = laneSpine[i], b = laneSpine[i + 1];
            glm::vec2 ab = b - a;
            float segLen = glm::length(ab);
            if (segLen < 1e-4f) continue;
            glm::vec2 dir = ab / segLen;
            glm::vec2 perp(-dir.y, dir.x);

            float tStart = (i == bestSeg) ? std::min(1.0f, bestT + (4.5f / segLen)) : (4.5f / segLen);
            for (float t = tStart; t < 0.92f; t += (9.0f / segLen)) {
                roadPath.push_back(pickBestOffset(a + ab * t, perp));
            }
            bool isFinal = (i + 2 == laneSpine.size());
            roadPath.push_back(isFinal ? b : pickBestOffset(b, perp));
        }
        if (roadPath.empty()) roadPath.push_back({0.0f, 0.0f});
        return roadPath;
    }

    auto worldToCell = [&](glm::vec2 p) -> glm::ivec2 {
        int gx = std::clamp(static_cast<int>((p.x + arenaRadius_) / cellSize), 0, kRes - 1);
        int gz = std::clamp(static_cast<int>((p.y + arenaRadius_) / cellSize), 0, kRes - 1);
        return {gx, gz};
    };

    glm::ivec2 startC = worldToCell(startXZ);
    glm::ivec2 goalC = worldToCell({0.0f, 0.0f});

    constexpr int kN = kRes * kRes;
    std::array<float, kN> gScore;
    std::array<int, kN> cameFrom;
    std::array<bool, kN> closed{};
    gScore.fill(1e9f);
    cameFrom.fill(-1);

    struct Node {
        int idx;
        float f;
        bool operator>(const Node& o) const noexcept { return f > o.f; }
    };
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

    int startIdx = startC.y * kRes + startC.x;
    int goalIdx = goalC.y * kRes + goalC.x;
    gScore[startIdx] = 0.0f;
    open.push({startIdx, glm::length(startXZ)});

    static constexpr int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int kDz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    static constexpr float kStepD[8] = {1.0f, 1.0f, 1.0f, 1.0f, 1.414f, 1.414f, 1.414f, 1.414f};

    bool reached = false;
    while (!open.empty()) {
        Node cur = open.top();
        open.pop();
        if (cur.idx == goalIdx) {
            reached = true;
            break;
        }
        if (closed[cur.idx]) continue;
        closed[cur.idx] = true;

        int cx = cur.idx % kRes;
        int cz = cur.idx / kRes;

        for (int d = 0; d < 8; ++d) {
            int nx = cx + kDx[d];
            int nz = cz + kDz[d];
            if (nx < 0 || nx >= kRes || nz < 0 || nz >= kRes) continue;
            int nIdx = nz * kRes + nx;
            if (closed[nIdx]) continue;

            glm::vec2 nPos = CellWorldCenter(nx, nz);
            if (glm::length(nPos) > arenaRadius_ - 1.5f) continue;

            // Keep enemies strictly within the lane's tactical corridor (at least 1.05 cells wide so grid stays connected)
            if (!laneSpine.empty() && nIdx != goalIdx) {
                float dLane = DistToPolyline2D(nPos, laneSpine);
                float safeCorridor = std::max(corridorHalfWidth, cellSize * 1.05f);
                if (dLane > safeCorridor && glm::length(nPos) > 10.0f) continue;
            }

            float threat = cells_[nIdx];
            float stepCost = kStepD[d] * (1.0f + std::clamp(avoidanceWeight, 0.0f, 1.0f) * 2.8f * threat);
            float tentG = gScore[cur.idx] + stepCost;
            if (tentG < gScore[nIdx]) {
                gScore[nIdx] = tentG;
                cameFrom[nIdx] = cur.idx;
                float h = glm::length(glm::vec2(static_cast<float>(nx - goalC.x), static_cast<float>(nz - goalC.y)));
                open.push({nIdx, tentG + h});
            }
        }
    }

    std::vector<glm::vec2> path;
    if (!reached) {
        // Forward-only fallback: NEVER return laneSpine[0] behind startXZ!
        if (laneSpine.size() >= 2) {
            size_t bestSeg = 0;
            float bestD = 1e9f;
            for (size_t i = 0; i + 1 < laneSpine.size(); ++i) {
                float d = DistToSeg2D(startXZ, laneSpine[i], laneSpine[i + 1]);
                if (d < bestD) { bestD = d; bestSeg = i; }
            }
            for (size_t i = bestSeg + 1; i < laneSpine.size(); ++i) {
                path.push_back(laneSpine[i]);
            }
            if (!path.empty()) return path;
        }
        path.push_back({0.0f, 0.0f});
        return path;
    }

    std::vector<glm::vec2> rev;
    int cur = goalIdx;
    while (cur != -1 && cur != startIdx) {
        if (cur == goalIdx) rev.push_back({0.0f, 0.0f});
        else rev.push_back(CellWorldCenter(cur % kRes, cur / kRes));
        cur = cameFrom[cur];
    }
    std::reverse(rev.begin(), rev.end());

    // Thin to <= 10 smooth waypoints while preserving start/end
    if (rev.size() <= 10) return rev;
    size_t stride = std::max<size_t>(1, rev.size() / 9);
    for (size_t i = 0; i + 1 < rev.size(); i += stride) {
        path.push_back(rev[i]);
    }
    path.push_back({0.0f, 0.0f});
    return path;
}

void HelioWaveCommander::Analyze(const std::vector<BeamSegment>& beams, float heartHpFrac) {
    float rPow = 0.0f, gPow = 0.0f, bPow = 0.0f, wPow = 0.0f;
    for (const auto& b : beams) {
        uint8_t m = b.spectrum & 7u;
        if (m == SpecWhite) wPow += b.power;
        else {
            if (m & SpecRed) rPow += b.power;
            if (m & SpecGreen) gPow += b.power;
            if (m & SpecBlue) bPow += b.power;
        }
    }
    float tot = std::max(rPow + gPow + bPow + wPow, 1e-3f);
    tel_.redShare = rPow / tot;
    tel_.greenShare = gPow / tot;
    tel_.blueShare = bPow / tot;
    tel_.whiteShare = wPow / tot;

    if (heartHpFrac < 0.60f) {
        tel_.mercyActive = true;
        tel_.counterPct = 10;
        tel_.bountyMult = 1.15f;
        tel_.stanceName = "Mercy Relief";
        tel_.counterReason = "Heart < 60%: reduced counter-shields & +15% Lumen bounties";
        dominantSpec_ = SpecWhite;
        return;
    }

    tel_.mercyActive = false;
    tel_.bountyMult = 1.0f;
    tel_.counterPct = 28; // Hard-capped <= 30% for fair, beatable counterplay

    if (tel_.redShare >= tel_.blueShare && tel_.redShare >= tel_.greenShare && tel_.redShare > 0.32f) {
        dominantSpec_ = SpecRed;
        tel_.stanceName = "Anti-Red Shield Push";
        tel_.counterReason = "Heavy Red IR detected -> +28% Blue-shielded Phase Wraiths";
    } else if (tel_.blueShare >= tel_.redShare && tel_.blueShare >= tel_.greenShare && tel_.blueShare > 0.32f) {
        dominantSpec_ = SpecBlue;
        tel_.stanceName = "Anti-Blue Armor Push";
        tel_.counterReason = "Heavy Blue UV detected -> +28% Red-weak Basalt Hulks";
    } else if (tel_.greenShare > 0.32f) {
        dominantSpec_ = SpecGreen;
        tel_.stanceName = "Anti-Green Flanking";
        tel_.counterReason = "Heavy Green Harmonic -> +28% cloaked Umbra & Sprinters";
    } else {
        dominantSpec_ = SpecWhite;
        tel_.counterPct = 18;
        tel_.stanceName = "Balanced Assault";
        tel_.counterReason = "Well-balanced spectrum -> mixed tactical vanguard";
    }
}

GeneratedArena GenerateAIEvolvedArena(uint32_t seed) {
    uint32_t rng = (seed == 0u) ? 0xA1E701u : (seed * 747796405u + 2891336453u);
    GeneratedArena best;
    best.fitnessScore = -1;

    static constexpr const char* kTitles[4] = {
        "AI Evolved Astral Crucible",
        "AI Evolved Twin-Spiral Sanctum",
        "AI Evolved Tri-Star Observatory",
        "AI Evolved Nebula Conduit"
    };

    for (int cand = 0; cand < 12; ++cand) {
        GeneratedArena g;
        g.laneCount = (cand % 3 == 2) ? 3 : 2;
        g.sunAngleDeg = RandRange(rng, -165.0f, 165.0f);
        float baseRot = RandRange(rng, 0.0f, 2.0f * kPi);
        float curveAmp = RandRange(rng, 0.35f, 0.72f);

        float sunRad = g.sunAngleDeg * (kPi / 180.0f);
        float emAngles[3] = {
            std::atan2(-std::sin(sunRad), -std::cos(sunRad)),
            std::atan2(-std::cos(sunRad),  std::sin(sunRad)),
            std::atan2(-(-std::sin(sunRad) * 0.6f + std::cos(sunRad) * 0.8f), -(-std::cos(sunRad) * 0.6f - std::sin(sunRad) * 0.8f))
        };
        const int emCount = (g.laneCount >= 3) ? 3 : 2;
        float minLen = 1e9f;
        for (int l = 0; l < g.laneCount; ++l) {
            float a0 = baseRot + static_cast<float>(l) * (2.0f * kPi / static_cast<float>(g.laneCount));
            // Enforce >= 20 deg clearance from Solar Emitter turret angles so portals never overlap emitters!
            for (int tries = 0; tries < 6; ++tries) {
                bool clash = false;
                for (int ei = 0; ei < emCount; ++ei) {
                    float diff = std::remainder(a0 - emAngles[ei], 2.0f * kPi);
                    if (std::abs(diff) < 0.36f) { clash = true; break; }
                }
                if (!clash) break;
                a0 += 0.40f;
            }
            std::vector<glm::vec2> pts;
            const int segs = 5;
            float laneLen = 0.0f;
            for (int s = 0; s <= segs; ++s) {
                float t = static_cast<float>(s) / static_cast<float>(segs);
                float r = 74.0f * (1.0f - t);
                float swirl = a0 + std::sin(t * kPi) * curveAmp * ((l % 2 == 0) ? 1.0f : -1.0f);
                glm::vec2 p = (s == segs) ? glm::vec2(0.0f, 0.0f) : glm::vec2(std::cos(swirl) * r, std::sin(swirl) * r);
                if (!pts.empty()) laneLen += glm::length(p - pts.back());
                pts.push_back(p);
            }
            minLen = std::min(minLen, laneLen);
            g.lanes.push_back(std::move(pts));
        }

        // Place 2-4 decorative obsidian pillars safely off-lane
        int pillarCount = 2 + (cand % 3);
        for (int p = 0; p < pillarCount * 3 && static_cast<int>(g.pillarPositionsXZ.size()) < pillarCount; ++p) {
            float pa = RandRange(rng, 0.0f, 2.0f * kPi);
            float pr = RandRange(rng, 26.0f, 60.0f);
            glm::vec2 candP(std::cos(pa) * pr, std::sin(pa) * pr);
            bool clear = true;
            for (const auto& lane : g.lanes) {
                if (DistToPolyline2D(candP, lane) < 11.0f) { clear = false; break; }
            }
            for (const auto& ex : g.pillarPositionsXZ) {
                if (glm::length(candP - ex) < 14.0f) { clear = false; break; }
            }
            if (clear) g.pillarPositionsXZ.push_back(candP);
        }

        // Evaluate evolutionary fitness score (0..100)
        float lenScore = std::clamp((minLen - 68.0f) / 22.0f, 0.0f, 1.0f) * 45.0f;
        float buildPct = 86.0f - static_cast<float>(g.lanes.size()) * 4.0f - static_cast<float>(g.pillarPositionsXZ.size()) * 2.5f;
        float buildScore = std::clamp((buildPct - 55.0f) / 30.0f, 0.0f, 1.0f) * 35.0f;
        float pillarScore = (g.pillarPositionsXZ.size() >= 2) ? 20.0f : 12.0f;

        g.minLaneLength = minLen;
        g.buildablePct = buildPct;
        g.fitnessScore = std::clamp(static_cast<int>(lenScore + buildScore + pillarScore), 65, 98);
        g.arenaTitle = kTitles[(seed + static_cast<uint32_t>(cand)) % 4];

        if (g.fitnessScore > best.fitnessScore) {
            best = std::move(g);
        }
    }
    return best;
}

} // namespace primordia::helioclast
