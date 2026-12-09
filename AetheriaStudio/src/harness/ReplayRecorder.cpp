#include "harness/ReplayRecorder.hpp"

namespace primordia::harness {

bool ReplayRecorder::StartRecording(const std::filesystem::path& outputPath, uint64_t seed) {
    StopRecording();
    if (outputPath.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(outputPath.parent_path(), ec);
    }
    file_.open(outputPath, std::ios::out | std::ios::trunc);
    if (!file_.is_open()) return false;

    file_ << "# PRIMORDIA Deterministic Replay (seed=" << seed << ")\n";
    lastEventTick_ = 0;
    active_ = true;
    return true;
}

void ReplayRecorder::StopRecording() {
    if (active_) {
        file_.flush();
        file_.close();
        active_ = false;
    }
}

void ReplayRecorder::FlushWait(uint64_t tick) {
    if (tick > lastEventTick_) {
        file_ << "wait " << (tick - lastEventTick_) << "\n";
        lastEventTick_ = tick;
    }
}

void ReplayRecorder::RecordTick(uint64_t /*tick*/) {
    // Only emits wait deltas when discrete commands occur
}

void ReplayRecorder::RecordCommand(uint64_t tick, const std::string& commandLine) {
    if (!active_) return;
    FlushWait(tick);
    file_ << commandLine << "\n";
}

} // namespace primordia::harness
