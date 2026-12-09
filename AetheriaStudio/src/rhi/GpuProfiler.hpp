#pragma once

#include "rhi/GLHandles.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace primordia::rhi {

struct PassTiming {
    std::string name;
    double lastMs = 0.0;
    double smoothMs = 0.0;
};

// Triple-buffered GL_TIMESTAMP (GLuint64) GPU pass profiler reading frame N-2 only (zero CPU stalls).
class GpuProfiler {
public:
    static constexpr size_t kFramesInFlight = 3;
    static constexpr size_t kMaxPasses = 32;

    void Initialize();
    void Shutdown();

    void BeginFrame();
    void BeginPass(const std::string& name);
    void EndPass();
    void EndFrame();
    void ResetResults() noexcept;

    const std::vector<PassTiming>& Results() const noexcept { return results_; }
    double TotalGpuMs() const noexcept { return totalGpuMs_; }

private:
    struct PassQuerySlot {
        std::string name;
        Query startQuery;
        Query endQuery;
    };

    struct FrameSlot {
        std::array<PassQuerySlot, kMaxPasses> slots;
        size_t passCount = 0;
        bool submitted = false;
    };

    std::array<FrameSlot, kFramesInFlight> frames_;
    size_t writeIndex_ = 0;
    uint64_t frameNumber_ = 0;
    bool initialized_ = false;
    bool passOpen_ = false;

    std::vector<PassTiming> results_;
    double totalGpuMs_ = 0.0;
};

} // namespace primordia::rhi
