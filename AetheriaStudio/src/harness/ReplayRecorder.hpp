#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace primordia::harness {

// Deterministic input & command replay recorder (Master Plan M4).
// Writes human-readable .cmd scripts compatible with ScriptRunner so any live session
// can be replayed identically frame-for-frame in headless mode.
class ReplayRecorder {
public:
    bool StartRecording(const std::filesystem::path& outputPath, uint64_t seed);
    void StopRecording();
    bool IsRecording() const noexcept { return active_; }

    void RecordTick(uint64_t tick);
    void RecordCommand(uint64_t tick, const std::string& commandLine);

private:
    void FlushWait(uint64_t tick);

    std::ofstream file_;
    uint64_t lastEventTick_ = 0;
    bool active_ = false;
};

} // namespace primordia::harness
