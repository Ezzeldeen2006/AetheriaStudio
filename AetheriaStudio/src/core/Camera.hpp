#pragma once

#include <glm/glm.hpp>

namespace primordia {

// God-game orbital camera with clamped pitch, WASD/pan/orbit/zoom,
// Reversed-Z [1->0] scene projection, and standard forward-Z projection for ImGuizmo.
class Camera {
public:
    Camera() = default;

    void SetViewport(int width, int height) noexcept;
    void SetPanBounds(float maxRadius) noexcept { maxPanRadius_ = maxRadius; }
    void SetScoutMode(bool enabled) noexcept { scoutMode_ = enabled; ClampAngles(); }
    void SetScoutMinPitch(float minPitchDeg) noexcept { scoutMinPitchDeg_ = minPitchDeg; ClampAngles(); }
    bool IsScoutMode() const noexcept { return scoutMode_; }
    void SetTargetY(float y) noexcept { target_.y = y; }
    void SetLookTarget(const glm::vec3& target, float distance, float yawDeg, float pitchDeg, bool resetTrauma = true) noexcept;
    void SetCinematicLook(const glm::vec3& target, float distance, float yawDeg, float pitchDeg, float dt) noexcept;
    void SetPositionAndAngles(const glm::vec3& position, float yawDeg, float pitchDeg) noexcept;

    void Pan(float rightDelta, float forwardDelta, float dt = 1.0f / 60.0f) noexcept;
    void Orbit(float yawDeltaDeg, float pitchDeltaDeg) noexcept;
    void Zoom(float scrollDelta) noexcept;

    void FlyTo(const glm::vec3& target, float distance, float yawDeg, float pitchDeg, float durationSec = 0.85f) noexcept;
    void AddTrauma(float amount) noexcept;
    void Update(float dt) noexcept;

    glm::vec3 Position() const noexcept;
    glm::vec3 Target() const noexcept { return target_; }
    glm::vec3 Forward() const noexcept;
    glm::vec3 Right() const noexcept;
    glm::vec3 Up() const noexcept;

    float Distance() const noexcept { return distance_; }
    float YawDeg() const noexcept { return yawDeg_; }
    float PitchDeg() const noexcept { return pitchDeg_; }
    float FovYDeg() const noexcept { return fovYDeg_; }
    float NearPlane() const noexcept { return nearPlane_; }
    float FarPlane() const noexcept { return farPlane_; }
    float Aspect() const noexcept { return aspect_; }

    glm::mat4 GetView() const noexcept;
    glm::mat4 GetReversedZProj() const noexcept;
    glm::mat4 GetStandardProj() const noexcept;

    // Extracts 6 normalized inward-pointing world-space frustum planes for GPU culling
    void ExtractFrustumPlanes(glm::vec4 outPlanes[6]) const noexcept;

    // Exact linear eye depth recovery from Reversed-Z NDC depth in [0, 1]
    float LinearizeReversedZ(float ndcDepth) const noexcept;

    static glm::mat4 MakeReversedZPerspective(float fovYRad, float aspect, float nearPlane, float farPlane) noexcept;

private:
    void ClampAngles() noexcept;

    glm::vec3 target_{0.0f, 8.0f, 0.0f};
    float distance_ = 165.0f;
    float yawDeg_ = 22.0f;
    float pitchDeg_ = 24.0f;

    float fovYDeg_ = 45.0f;
    float nearPlane_ = 0.35f;
    float farPlane_ = 6500.0f;
    float aspect_ = 16.0f / 9.0f;

    // Smooth velocity damping for pan & zoom
    glm::vec2 panVel_{0.0f};
    float zoomVel_ = 0.0f;
    float maxPanRadius_ = 360.0f;
    bool scoutMode_ = false;
    float scoutMinPitchDeg_ = -14.0f;

    // Smooth camera fly-to & disaster trauma shake
    bool flying_ = false;
    glm::vec3 flyStartTarget_{0.0f}, flyGoalTarget_{0.0f};
    float flyStartDist_ = 220.0f, flyGoalDist_ = 220.0f;
    float flyStartYaw_ = 0.0f, flyGoalYaw_ = 0.0f;
    float flyStartPitch_ = 30.0f, flyGoalPitch_ = 30.0f;
    float flyElapsed_ = 0.0f, flyDuration_ = 0.85f;
    float trauma_ = 0.0f;
    float shakeTime_ = 0.0f;
};

} // namespace primordia
