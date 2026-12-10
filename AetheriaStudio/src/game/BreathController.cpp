#include "game/BreathController.hpp"

#include <algorithm>
#include <cmath>

namespace primordia::game {

void BreathController::Reset() {
    state_ = BreathState{};
    hasGpuProbe_ = false;
    lastCursorProbe_ = glm::vec4(0.0f);
    ribbonInit_ = false;
    scriptedMode_ = 0;
    scriptedTicksLeft_ = 0;
    scriptedFilter_ = BreathMaterial::None;
}

void BreathController::AdjustRadius(float delta) noexcept {
    state_.radius = std::clamp(state_.radius + delta, 10.0f, 44.0f);
}

void BreathController::SetRadius(float r) noexcept {
    state_.radius = std::clamp(r, 10.0f, 44.0f);
}

bool BreathController::UpdateCursorFromMouse(
    const Camera& camera,
    const sim::IslandHeightfield& hf,
    float mouseX, float mouseY,
    float viewportW, float viewportH) {
    if (viewportW < 2.0f || viewportH < 2.0f) return false;

    float ndcX = (2.0f * mouseX / viewportW) - 1.0f;
    float ndcY = 1.0f - (2.0f * mouseY / viewportH);

    // Unproject using standard [-1, 1] forward-Z VP so ray direction is trivially exact
    glm::mat4 invVP = glm::inverse(camera.GetStandardProj() * camera.GetView());
    glm::vec4 nearPt = invVP * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    glm::vec4 farPt  = invVP * glm::vec4(ndcX, ndcY,  1.0f, 1.0f);
    if (std::abs(nearPt.w) < 1e-5f || std::abs(farPt.w) < 1e-5f) {
        state_.cursorValid = false;
        return false;
    }
    nearPt /= nearPt.w;
    farPt  /= farPt.w;

    glm::vec3 ro = glm::vec3(nearPt);
    glm::vec3 rayDiff = glm::vec3(farPt - nearPt);
    float rayLen = glm::length(rayDiff);
    if (!std::isfinite(rayLen) || rayLen < 1e-5f) {
        state_.cursorValid = false;
        return false;
    }
    glm::vec3 rd = rayDiff / rayLen;

    const float halfWorld = hf.params.worldSize * 0.5f;
    const float seaLevel  = hf.params.seaLevel;

    // Coarse-to-fine raymarch against max(terrain, seaLevel)
    float prevT = 0.0f;
    float prevDiff = 1.0f;
    bool hit = false;
    float hitT = 0.0f;

    const float maxDist = 1400.0f;
    const float step = 2.5f;
    for (float t = 1.0f; t <= maxDist; t += step) {
        glm::vec3 p = ro + rd * t;
        float surfH = seaLevel;
        if (std::abs(p.x) <= halfWorld && std::abs(p.z) <= halfWorld) {
            surfH = std::max(hf.SampleHeight(p.x, p.z), seaLevel);
        }
        float diff = p.y - surfH;
        if (diff <= 0.0f) {
            // Binary refine hit interval [prevT, t]
            float lo = prevT;
            float hi = t;
            for (int k = 0; k < 6; ++k) {
                float mid = 0.5f * (lo + hi);
                glm::vec3 mp = ro + rd * mid;
                float ms = (std::abs(mp.x) <= halfWorld && std::abs(mp.z) <= halfWorld)
                    ? std::max(hf.SampleHeight(mp.x, mp.z), seaLevel) : seaLevel;
                if (mp.y - ms <= 0.0f) hi = mid;
                else lo = mid;
            }
            hitT = 0.5f * (lo + hi);
            hit = true;
            break;
        }
        prevT = t;
        prevDiff = diff;
        (void)prevDiff;
    }

    if (!hit && rd.y < -1e-4f) {
        hitT = (seaLevel - ro.y) / rd.y;
        hit = (hitT > 0.0f && hitT < 2000.0f);
    }

    if (hit) {
        glm::vec3 wp = ro + rd * hitT;
        if (!std::isfinite(wp.x) || !std::isfinite(wp.z)) {
            state_.cursorValid = false;
            return false;
        }
        float limit = halfWorld - 4.0f;
        state_.cursorXZ.x = std::clamp(wp.x, -limit, limit);
        state_.cursorXZ.y = std::clamp(wp.z, -limit, limit);
        if (!hasGpuProbe_) {
            state_.cursorY = std::max(hf.SampleHeight(state_.cursorXZ.x, state_.cursorXZ.y), seaLevel);
        }
    }
    state_.cursorValid = hit;
    return hit;
}

void BreathController::SetCursorWorldXZ(float worldX, float worldZ, const sim::IslandHeightfield& hf) {
    float limit = hf.params.worldSize * 0.5f - 4.0f;
    state_.cursorXZ.x = std::clamp(worldX, -limit, limit);
    state_.cursorXZ.y = std::clamp(worldZ, -limit, limit);
    state_.cursorY = std::max(hf.SampleHeight(state_.cursorXZ.x, state_.cursorXZ.y), hf.params.seaLevel);
    state_.cursorValid = true;
}

void BreathController::SyncGpuCursorProbe(const glm::vec4& cursorSample, float seaLevel) {
    lastCursorProbe_ = cursorSample;
    seaLevel_ = seaLevel;
    hasGpuProbe_ = true;
    float surf = cursorSample.x + std::max(cursorSample.z, cursorSample.w);
    if (std::isfinite(surf)) {
        state_.cursorY = std::max(surf, seaLevel);
    }
    if (cursorSample.w > 0.04f) {
        state_.hoveredMat = BreathMaterial::Lava;
        state_.hoveredDepthM = cursorSample.w;
    } else if (cursorSample.z > 0.08f) {
        state_.hoveredMat = BreathMaterial::Water;
        state_.hoveredDepthM = cursorSample.z;
    } else if (cursorSample.y > 0.04f) {
        state_.hoveredMat = BreathMaterial::Sand;
        state_.hoveredDepthM = cursorSample.y;
    } else if (cursorSample.x > seaLevel + 0.15f) {
        state_.hoveredMat = BreathMaterial::Soil;
        state_.hoveredDepthM = std::max(cursorSample.x - seaLevel, 0.5f);
    } else {
        state_.hoveredMat = BreathMaterial::Water;
        state_.hoveredDepthM = std::max(cursorSample.z, 0.5f);
    }
}

void BreathController::StartScriptedAction(
    int mode, float worldX, float worldZ, int ticks,
    BreathMaterial filter, const sim::IslandHeightfield& hf) {
    SetCursorWorldXZ(worldX, worldZ, hf);
    scriptedMode_ = mode;
    scriptedTicksLeft_ = std::max(ticks, 1);
    scriptedFilter_ = filter;
}

BreathMaterial BreathController::ResolveInhaleMaterial() const noexcept {
    // Explicit scripted or hotkey element lock overrides remaining residue cleanly
    if (scriptedTicksLeft_ > 0 && scriptedFilter_ != BreathMaterial::None) {
        return scriptedFilter_;
    }
    if (state_.pickupFilter != BreathMaterial::None) {
        return state_.pickupFilter;
    }
    // In Auto mode, keep topping up the same carried element ONLY if that element is actually drawable under cursor;
    // otherwise smoothly switch to whatever element is directly under the player's cursor so LMB never locks out!
    if (state_.fill > 0.02f && state_.carried != BreathMaterial::None) {
        bool carriedDrawable = true;
        if (hasGpuProbe_) {
            if (state_.carried == BreathMaterial::Lava && lastCursorProbe_.w < 0.02f) carriedDrawable = false;
            else if (state_.carried == BreathMaterial::Water && lastCursorProbe_.z < 0.03f) carriedDrawable = false;
            else if ((state_.carried == BreathMaterial::Sand || state_.carried == BreathMaterial::Soil) &&
                     lastCursorProbe_.y < 0.01f && lastCursorProbe_.x <= seaLevel_ + 0.10f) {
                carriedDrawable = false;
            }
        }
        if (carriedDrawable) {
            return state_.carried;
        }
    }
    // Auto-detect from live GPU cursor probe (Lava > Water > Sand > Soil)
    if (hasGpuProbe_) {
        if (lastCursorProbe_.w > 0.04f) return BreathMaterial::Lava;
        if (lastCursorProbe_.z > 0.08f) return BreathMaterial::Water;
        if (lastCursorProbe_.y > 0.04f) return BreathMaterial::Sand;
        if (lastCursorProbe_.x > seaLevel_ + 0.15f) return BreathMaterial::Soil;
        return BreathMaterial::Sand;
    }
    return (state_.cursorY <= seaLevel_ + 0.15f) ? BreathMaterial::Water : BreathMaterial::Sand;
}

rhi::BrushUBO BreathController::StepTick(bool wantInhale, bool wantExhale, float dt) {
    bool scriptedActive = (scriptedTicksLeft_ > 0);
    if (scriptedActive) {
        wantInhale = (scriptedMode_ == 1);
        wantExhale = (scriptedMode_ == 2);
        --scriptedTicksLeft_;
    } else if (!state_.cursorValid) {
        wantInhale = false;
        wantExhale = false;
    }

    rhi::BrushUBO ubo{};
    ubo.cursorPosRad = glm::vec4(state_.cursorXZ.x, state_.cursorXZ.y, state_.radius, 0.0f);
    ubo.matAmount = glm::vec4(static_cast<float>(static_cast<int>(state_.carried)), 0.0f, state_.carriedTempC, dt);

    state_.activeMode = 0;

    // Rate scales slightly with brush size; takes ~1.3s to fill orb completely, ~1.4s to pour out
    constexpr float kFillPerSec  = 0.85f;
    constexpr float kDrainPerSec = 0.76f;
    constexpr float kPeakBrushRateMPerSec = 9.2f;

    if (wantInhale && state_.fill < 0.999f) {
        BreathMaterial mat = ResolveInhaleMaterial();
        bool canDraw = true;
        if (hasGpuProbe_ && !scriptedActive) {
            if (mat == BreathMaterial::Lava && lastCursorProbe_.w < 0.02f) canDraw = false;
            else if (mat == BreathMaterial::Water && lastCursorProbe_.z < 0.03f) canDraw = false;
            else if ((mat == BreathMaterial::Sand || mat == BreathMaterial::Soil) &&
                     lastCursorProbe_.y < 0.01f && lastCursorProbe_.x <= seaLevel_ + 0.10f) {
                canDraw = false;
            }
        }
        if (canDraw && mat != BreathMaterial::None) {
            if (state_.carried != mat) {
                state_.fill = 0.0f; // Switching element cleanly purges residue
            }
            state_.carried = mat;
            state_.fill = std::min(1.0f, state_.fill + kFillPerSec * dt);
            if (mat == BreathMaterial::Lava) {
                state_.carriedTempC = 1160.0f;
            }
            state_.activeMode = 1;
            ubo.cursorPosRad.w = 1.0f;
            ubo.matAmount = glm::vec4(static_cast<float>(static_cast<int>(mat)), kPeakBrushRateMPerSec, state_.carriedTempC, dt);
        }
    } else if (wantExhale && state_.fill > 0.0f && state_.carried != BreathMaterial::None) {
        BreathMaterial mat = state_.carried;
        float used = std::min(state_.fill, kDrainPerSec * dt);
        state_.fill -= used;
        state_.activeMode = 2;
        ubo.cursorPosRad.w = 2.0f;
        ubo.matAmount = glm::vec4(static_cast<float>(static_cast<int>(mat)), kPeakBrushRateMPerSec * 1.15f, state_.carriedTempC, dt);
        if (state_.fill <= 0.006f) {
            state_.fill = 0.0f;
            state_.carried = BreathMaterial::None;
        }
    } else {
        // Idle hover: still pass cursorPosRad with mode=0 so breath_brush.comp updates live GPU cursorSample!
        BreathMaterial previewMat = (state_.fill > 0.02f) ? state_.carried : ResolveInhaleMaterial();
        ubo.matAmount.x = static_cast<float>(static_cast<int>(previewMat));
    }

    return ubo;
}

glm::vec3 BreathController::OrbWorldPosition(float simTime) const noexcept {
    float bob = std::sin(simTime * 2.8f) * 0.65f;
    float hoverH = (state_.activeMode == 1) ? 8.2f : ((state_.activeMode == 2) ? 10.6f : 14.5f);
    return glm::vec3(state_.cursorXZ.x, state_.cursorY + hoverH + bob, state_.cursorXZ.y);
}

float BreathController::OrbWorldRadius() const noexcept {
    return 1.65f + std::sqrt(std::clamp(state_.fill, 0.0f, 1.0f)) * 3.55f;
}

void BreathController::UpdateRibbon(float dt, float simTime) noexcept {
    glm::vec3 head = OrbWorldPosition(simTime);
    if (!ribbonInit_) {
        for (size_t i = 0; i < spiritRibbon_.size(); ++i) {
            spiritRibbon_[i] = head + glm::vec3(0.0f, static_cast<float>(i) * 0.45f, static_cast<float>(i) * 0.9f);
        }
        ribbonInit_ = true;
        return;
    }
    spiritRibbon_[0] = head;
    float follow = std::clamp(dt * 18.0f, 0.15f, 0.95f);
    for (size_t i = 1; i < spiritRibbon_.size(); ++i) {
        float fi = static_cast<float>(i);
        glm::vec3 swirl(
            std::sin(simTime * 4.2f - fi * 0.55f) * (0.35f + 0.08f * fi),
            std::cos(simTime * 3.4f - fi * 0.45f) * 0.25f + 0.18f,
            std::cos(simTime * 4.2f - fi * 0.55f) * (0.35f + 0.08f * fi));
        glm::vec3 target = spiritRibbon_[i - 1] + swirl * 0.42f;
        glm::vec3 delta = target - spiritRibbon_[i];
        float len = glm::length(delta);
        if (len > 1.8f) {
            spiritRibbon_[i] = target - (delta / len) * 1.8f;
        } else {
            spiritRibbon_[i] = glm::mix(spiritRibbon_[i], target, follow);
        }
    }
}

} // namespace primordia::game
