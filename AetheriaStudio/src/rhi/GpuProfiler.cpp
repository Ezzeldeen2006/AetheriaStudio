#include "rhi/GpuProfiler.hpp"

#include <algorithm>

namespace primordia::rhi {

void GpuProfiler::Initialize() {
    if (initialized_) return;
    for (size_t f = 0; f < kFramesInFlight; ++f) {
        for (size_t p = 0; p < kMaxPasses; ++p) {
            std::string prefix = "GpuTimer_F" + std::to_string(f) + "_P" + std::to_string(p);
            frames_[f].slots[p].startQuery.Create(GL_TIMESTAMP, prefix + "_Start");
            frames_[f].slots[p].endQuery.Create(GL_TIMESTAMP, prefix + "_End");
        }
        frames_[f].passCount = 0;
        frames_[f].submitted = false;
    }
    initialized_ = true;
}

void GpuProfiler::Shutdown() {
    for (auto& f : frames_) {
        for (auto& s : f.slots) {
            s.startQuery.Reset();
            s.endQuery.Reset();
        }
        f.passCount = 0;
        f.submitted = false;
    }
    results_.clear();
    totalGpuMs_ = 0.0;
    initialized_ = false;
}

void GpuProfiler::BeginFrame() {
    if (!initialized_) return;

    writeIndex_ = static_cast<size_t>(frameNumber_ % kFramesInFlight);

    // Read frame N-2 (which is the slot we are about to reuse after 2 intervening frames)
    FrameSlot& readSlot = frames_[writeIndex_];
    if (readSlot.submitted && readSlot.passCount > 0) {
        GLint lastAvailable = 0;
        glGetQueryObjectiv(readSlot.slots[readSlot.passCount - 1].endQuery.Id(),
                           GL_QUERY_RESULT_AVAILABLE, &lastAvailable);
        if (lastAvailable == GL_TRUE) {
            double total = 0.0;
            // Keep existing pass rows stable so conditional passes (like 60Hz FluidSim on a 144Hz monitor)
            // never cause UI rows to jump/flicker vertically!
            for (auto& existing : results_) {
                existing.lastMs = 0.0;
            }

            for (size_t i = 0; i < readSlot.passCount; ++i) {
                GLuint64 tStart = 0;
                GLuint64 tEnd = 0;
                glGetQueryObjectui64v(readSlot.slots[i].startQuery.Id(), GL_QUERY_RESULT, &tStart);
                glGetQueryObjectui64v(readSlot.slots[i].endQuery.Id(), GL_QUERY_RESULT, &tEnd);
                double ms = (tEnd >= tStart) ? static_cast<double>(tEnd - tStart) * 1e-6 : 0.0;
                total += ms;

                bool found = false;
                for (auto& existing : results_) {
                    if (existing.name == readSlot.slots[i].name) {
                        existing.lastMs = ms;
                        existing.smoothMs = existing.smoothMs * 0.88 + ms * 0.12;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    results_.push_back(PassTiming{readSlot.slots[i].name, ms, ms});
                }
            }

            // Keep rows cleanly sorted by pass prefix (P00, P01, P01b, ..., P10)
            std::sort(results_.begin(), results_.end(),
                      [](const PassTiming& a, const PassTiming& b) { return a.name < b.name; });
            totalGpuMs_ = total;
        }
    }

    readSlot.passCount = 0;
    readSlot.submitted = false;
    passOpen_ = false;
}

void GpuProfiler::BeginPass(const std::string& name) {
    if (!initialized_) return;
    FrameSlot& slot = frames_[writeIndex_];
    if (slot.passCount >= kMaxPasses) return;

    auto& entry = slot.slots[slot.passCount];
    entry.name = name;
    glQueryCounter(entry.startQuery.Id(), GL_TIMESTAMP);
    passOpen_ = true;
}

void GpuProfiler::EndPass() {
    if (!initialized_ || !passOpen_) return;
    FrameSlot& slot = frames_[writeIndex_];
    if (slot.passCount < kMaxPasses) {
        glQueryCounter(slot.slots[slot.passCount].endQuery.Id(), GL_TIMESTAMP);
        ++slot.passCount;
    }
    passOpen_ = false;
}

void GpuProfiler::EndFrame() {
    if (!initialized_) return;
    frames_[writeIndex_].submitted = true;
    ++frameNumber_;
}

void GpuProfiler::ResetResults() noexcept {
    results_.clear();
    totalGpuMs_ = 0.0;
    for (auto& f : frames_) {
        f.passCount = 0;
        f.submitted = false;
    }
    passOpen_ = false;
}

} // namespace primordia::rhi
