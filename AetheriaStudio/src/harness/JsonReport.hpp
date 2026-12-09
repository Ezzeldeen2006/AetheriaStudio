#pragma once

#include "rhi/GLContext.hpp"
#include "rhi/GpuProfiler.hpp"

#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace primordia::harness {

struct HarnessReport {
    bool headless = false;
    uint64_t seed = 42;
    uint64_t ticksRun = 0;
    int width = 0;
    int height = 0;
    std::string level;
    std::string gpuVendor;
    std::string gpuRenderer;
    std::string glVersion;
    rhi::GlErrorCounts glErrors;
    double totalGpuMs = 0.0;
    std::vector<rhi::PassTiming> passTimings;
    std::vector<std::string> screenshots;
    nlohmann::json metrics = nlohmann::json::object();
};

bool WriteHarnessReport(const HarnessReport& report, const std::filesystem::path& outputPath);

} // namespace primordia::harness
