#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace primordia {

class TimeStep {
public:
    static constexpr double kFixedDt = 1.0 / 60.0;
    static constexpr double kMaxFrameDt = 0.1;

    void BeginFrame(double rawDt) noexcept {
        if (!std::isfinite(rawDt)) rawDt = 0.0;
        lastRawDt_ = rawDt;
        double clamped = std::clamp(rawDt, 0.0, kMaxFrameDt);
        if (!paused_) {
            accumulator_ += clamped * static_cast<double>(timeScale_);
        }
    }

    void ClampAccumulator(double maxAcc = kFixedDt * 2.0) noexcept {
        if (accumulator_ > maxAcc) {
            accumulator_ = maxAcc;
        }
    }

    bool ConsumeTick() noexcept {
        if (accumulator_ >= kFixedDt) {
            accumulator_ -= kFixedDt;
            ++tickCount_;
            simTime_ += kFixedDt;
            return true;
        }
        return false;
    }

    // Used in deterministic headless mode: advance exactly one fixed tick per frame
    void StepDeterministicTick() noexcept {
        ++tickCount_;
        simTime_ += kFixedDt;
    }

    double Alpha() const noexcept { return accumulator_ / kFixedDt; }
    double FixedDt() const noexcept { return kFixedDt; }
    double SimTime() const noexcept { return simTime_; }
    double LastRawDt() const noexcept { return lastRawDt_; }
    uint64_t TickCount() const noexcept { return tickCount_; }

    bool IsPaused() const noexcept { return paused_; }
    void SetPaused(bool p) noexcept { paused_ = p; }
    void TogglePaused() noexcept { paused_ = !paused_; }

    float TimeScale() const noexcept { return timeScale_; }
    void SetTimeScale(float s) noexcept { timeScale_ = std::clamp(s, 0.25f, 4.0f); }

private:
    double accumulator_ = 0.0;
    double simTime_ = 0.0;
    double lastRawDt_ = kFixedDt;
    uint64_t tickCount_ = 0;
    float timeScale_ = 1.0f;
    bool paused_ = false;
};

} // namespace primordia
