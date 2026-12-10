#include "core/Camera.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace primordia {

void Camera::SetViewport(int width, int height) noexcept {
    if (width > 0 && height > 0) {
        aspect_ = static_cast<float>(width) / static_cast<float>(height);
    }
}

void Camera::SetLookTarget(const glm::vec3& target, float distance, float yawDeg, float pitchDeg, bool resetTrauma) noexcept {
    target_ = target;
    target_.x = std::clamp(target_.x, -maxPanRadius_, maxPanRadius_);
    target_.z = std::clamp(target_.z, -maxPanRadius_, maxPanRadius_);
    float minDist = scoutMode_ ? 4.0f : 16.0f;
    float maxDist = scoutMode_ ? 36.0f : 520.0f;
    distance_ = std::clamp(distance, minDist, maxDist);
    yawDeg_ = yawDeg;
    pitchDeg_ = pitchDeg;
    panVel_ = glm::vec2(0.0f);
    zoomVel_ = 0.0f;
    flying_ = false;
    if (resetTrauma) trauma_ = 0.0f;
    ClampAngles();
}

void Camera::SetCinematicLook(const glm::vec3& target, float distance, float yawDeg, float pitchDeg, float dt) noexcept {
    dt = std::clamp(dt, 0.0f, 0.05f);
    shakeTime_ += dt;
    if (trauma_ > 0.0f) {
        trauma_ = std::max(0.0f, trauma_ - dt * 1.15f);
    }
    target_ = target;
    distance_ = std::clamp(distance, 4.0f, 760.0f);
    yawDeg_ = std::isfinite(yawDeg) ? std::remainder(yawDeg, 360.0f) : 0.0f;
    pitchDeg_ = std::isfinite(pitchDeg) ? std::clamp(pitchDeg, -22.0f, 84.0f) : 20.0f;
    panVel_ = glm::vec2(0.0f);
    zoomVel_ = 0.0f;
    flying_ = false;
}

void Camera::SetPositionAndAngles(const glm::vec3& position, float yawDeg, float pitchDeg) noexcept {
    yawDeg_ = yawDeg;
    pitchDeg_ = pitchDeg;
    panVel_ = glm::vec2(0.0f);
    zoomVel_ = 0.0f;
    flying_ = false;
    trauma_ = 0.0f;
    ClampAngles();
    glm::vec3 fwd = Forward();
    target_ = position + fwd * distance_;
    target_.x = std::clamp(target_.x, -maxPanRadius_, maxPanRadius_);
    target_.z = std::clamp(target_.z, -maxPanRadius_, maxPanRadius_);
}

void Camera::ClampAngles() noexcept {
    if (!std::isfinite(pitchDeg_)) pitchDeg_ = 24.0f;
    if (!std::isfinite(yawDeg_)) yawDeg_ = 0.0f;
    float minPitch = scoutMode_ ? scoutMinPitchDeg_ : 10.0f;
    pitchDeg_ = std::clamp(pitchDeg_, minPitch, 82.0f);
    if (scoutMode_ && !flying_) {
        distance_ = std::clamp(distance_, 4.0f, 36.0f);
    }
    yawDeg_ = std::remainder(yawDeg_, 360.0f);
}

void Camera::Pan(float rightDelta, float forwardDelta, float dt) noexcept {
    flying_ = false;
    glm::vec3 flatForward = Forward();
    flatForward.y = 0.0f;
    float len = glm::length(flatForward);
    if (len > 1e-4f) {
        flatForward /= len;
    } else {
        flatForward = glm::vec3(0.0f, 0.0f, -1.0f);
    }
    glm::vec3 flatRight = glm::normalize(glm::cross(flatForward, glm::vec3(0.0f, 1.0f, 0.0f)));
    float speedScale = std::max(distance_ * 0.65f, 18.0f);
    glm::vec3 move = (flatRight * rightDelta + flatForward * forwardDelta) * speedScale;
    target_ += move;
    target_.x = std::clamp(target_.x, -maxPanRadius_, maxPanRadius_);
    target_.z = std::clamp(target_.z, -maxPanRadius_, maxPanRadius_);
    // Frame-rate independent smooth glide tail (normalize by dt so 60Hz and 240Hz feel identical!)
    const float safeDt = std::clamp(dt, 1.0f / 240.0f, 0.1f);
    const glm::vec2 instVel(move.x / safeDt, move.z / safeDt);
    panVel_ = glm::clamp(instVel * 0.30f, glm::vec2(-180.0f), glm::vec2(180.0f));
}

void Camera::Orbit(float yawDeltaDeg, float pitchDeltaDeg) noexcept {
    flying_ = false;
    yawDeg_ += yawDeltaDeg;
    pitchDeg_ += pitchDeltaDeg;
    ClampAngles();
}

void Camera::Zoom(float scrollDelta) noexcept {
    flying_ = false;
    float factor = std::pow(0.88f, scrollDelta);
    float minDist = scoutMode_ ? 4.0f : 16.0f;
    float maxDist = scoutMode_ ? 36.0f : 520.0f;
    distance_ = std::clamp(distance_ * factor, minDist, maxDist);
    zoomVel_ = -scrollDelta * distance_ * 0.25f;
}

void Camera::FlyTo(const glm::vec3& target, float distance, float yawDeg, float pitchDeg, float durationSec) noexcept {
    float minDist = scoutMode_ ? 4.0f : 16.0f;
    float maxDist = scoutMode_ ? 36.0f : 520.0f;
    float minPitch = scoutMode_ ? scoutMinPitchDeg_ : 10.0f;
    flyStartTarget_ = target_;
    flyGoalTarget_  = target;
    flyGoalTarget_.x = std::clamp(flyGoalTarget_.x, -maxPanRadius_, maxPanRadius_);
    flyGoalTarget_.z = std::clamp(flyGoalTarget_.z, -maxPanRadius_, maxPanRadius_);
    flyStartDist_   = distance_;
    flyGoalDist_    = std::clamp(distance, minDist, maxDist);
    flyStartYaw_    = yawDeg_;
    flyGoalYaw_     = yawDeg;
    flyStartPitch_  = pitchDeg_;
    flyGoalPitch_   = std::clamp(pitchDeg, minPitch, 82.0f);
    flyElapsed_     = 0.0f;
    flyDuration_    = std::max(durationSec, 0.05f);
    panVel_         = glm::vec2(0.0f);
    zoomVel_        = 0.0f;
    flying_         = true;
}

void Camera::AddTrauma(float amount) noexcept {
    trauma_ = std::clamp(trauma_ + amount, 0.0f, 1.0f);
}

void Camera::Update(float dt) noexcept {
    dt = std::clamp(dt, 0.0f, 0.05f);
    shakeTime_ += dt;
    if (trauma_ > 0.0f) {
        trauma_ = std::max(0.0f, trauma_ - dt * 1.15f);
    }
    if (!flying_) {
        float damp = std::exp(-12.0f * dt);
        target_.x = std::clamp(target_.x + panVel_.x * dt, -maxPanRadius_, maxPanRadius_);
        target_.z = std::clamp(target_.z + panVel_.y * dt, -maxPanRadius_, maxPanRadius_);
        panVel_ *= damp;
        float minDist = scoutMode_ ? 4.0f : 16.0f;
        float maxDist = scoutMode_ ? 36.0f : 520.0f;
        distance_ = std::clamp(distance_ + zoomVel_ * dt, minDist, maxDist);
        zoomVel_ *= damp;
    }
    if (flying_) {
        flyElapsed_ += dt;
        float t = std::clamp(flyElapsed_ / flyDuration_, 0.0f, 1.0f);
        float ease = 1.0f - std::pow(1.0f - t, 3.0f);
        target_   = glm::mix(flyStartTarget_, flyGoalTarget_, ease);
        distance_ = flyStartDist_ + (flyGoalDist_ - flyStartDist_) * ease;
        float dyaw = std::isfinite(flyGoalYaw_ - flyStartYaw_) ? std::remainder(flyGoalYaw_ - flyStartYaw_, 360.0f) : 0.0f;
        yawDeg_   = flyStartYaw_ + dyaw * ease;
        pitchDeg_ = flyStartPitch_ + (flyGoalPitch_ - flyStartPitch_) * ease;
        ClampAngles();
        if (t >= 1.0f) flying_ = false;
    }
}

glm::vec3 Camera::Position() const noexcept {
    float yawRad = glm::radians(yawDeg_);
    float pitchRad = glm::radians(pitchDeg_);
    glm::vec3 offset(
        std::cos(pitchRad) * std::sin(yawRad),
        std::sin(pitchRad),
        std::cos(pitchRad) * std::cos(yawRad)
    );
    return target_ + offset * distance_;
}

glm::vec3 Camera::Forward() const noexcept {
    return glm::normalize(target_ - Position());
}

glm::vec3 Camera::Right() const noexcept {
    return glm::normalize(glm::cross(Forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

glm::vec3 Camera::Up() const noexcept {
    return glm::normalize(glm::cross(Right(), Forward()));
}

glm::mat4 Camera::GetView() const noexcept {
    if (trauma_ > 0.005f) {
        float shake = trauma_ * trauma_;
        glm::vec3 jitter(
            std::sin(shakeTime_ * 37.0f) * 1.15f * shake,
            std::cos(shakeTime_ * 43.0f) * 0.85f * shake,
            std::sin(shakeTime_ * 29.0f) * 1.15f * shake);
        return glm::lookAtRH(Position() + jitter, target_ + jitter * 0.45f, glm::vec3(0.0f, 1.0f, 0.0f));
    }
    return glm::lookAtRH(Position(), target_, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Camera::MakeReversedZPerspective(float fovYRad, float aspect, float nearPlane, float farPlane) noexcept {
    float fy = 1.0f / std::tan(fovYRad * 0.5f);
    float invRange = 1.0f / (farPlane - nearPlane);

    glm::mat4 m(0.0f);
    m[0][0] = fy / aspect;
    m[1][1] = fy;
    m[2][2] = nearPlane * invRange;
    m[2][3] = -1.0f;
    m[3][2] = (farPlane * nearPlane) * invRange;
    return m;
}

glm::mat4 Camera::GetReversedZProj() const noexcept {
    return MakeReversedZPerspective(glm::radians(fovYDeg_), aspect_, nearPlane_, farPlane_);
}

glm::mat4 Camera::GetStandardProj() const noexcept {
    // Explicit [-1, 1] forward-Z projection for ImGuizmo regardless of GLM_FORCE_DEPTH_ZERO_TO_ONE
    return glm::perspectiveRH_NO(glm::radians(fovYDeg_), aspect_, nearPlane_, farPlane_);
}

void Camera::ExtractFrustumPlanes(glm::vec4 outPlanes[6]) const noexcept {
    // Classic Gribb-Hartmann extraction from standard [-1, 1] clip-space VP matrix
    const glm::mat4 m = GetStandardProj() * GetView();
    auto row = [&](int r) {
        return glm::vec4(m[0][r], m[1][r], m[2][r], m[3][r]);
    };
    const glm::vec4 r0 = row(0);
    const glm::vec4 r1 = row(1);
    const glm::vec4 r2 = row(2);
    const glm::vec4 r3 = row(3);

    outPlanes[0] = r3 + r0; // Left
    outPlanes[1] = r3 - r0; // Right
    outPlanes[2] = r3 + r1; // Bottom
    outPlanes[3] = r3 - r1; // Top
    outPlanes[4] = r3 + r2; // Near
    outPlanes[5] = r3 - r2; // Far

    for (int i = 0; i < 6; ++i) {
        float len = glm::length(glm::vec3(outPlanes[i]));
        if (len > 1e-6f) {
            outPlanes[i] /= len;
        }
    }
}

float Camera::LinearizeReversedZ(float ndcDepth) const noexcept {
    float denom = nearPlane_ + ndcDepth * (farPlane_ - nearPlane_);
    if (denom <= 1e-6f) {
        return farPlane_;
    }
    return (farPlane_ * nearPlane_) / denom;
}

} // namespace primordia
