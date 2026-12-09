#include "harness/JsonReport.hpp"

#include "core/Log.hpp"

#include <fstream>

namespace primordia::harness {

bool WriteHarnessReport(const HarnessReport& report, const std::filesystem::path& outputPath) {
    std::error_code ec;
    if (outputPath.has_parent_path()) {
        std::filesystem::create_directories(outputPath.parent_path(), ec);
    }

    nlohmann::json j;
    j["headless"] = report.headless;
    j["seed"] = report.seed;
    j["level"] = report.level;
    j["ticks_run"] = report.ticksRun;
    j["viewport"] = {{"width", report.width}, {"height", report.height}};
    j["gpu"] = {
        {"vendor", report.gpuVendor},
        {"renderer", report.gpuRenderer},
        {"version", report.glVersion}
    };
    j["gl_errors"] = {
        {"high", report.glErrors.high},
        {"medium", report.glErrors.medium},
        {"low", report.glErrors.low},
        {"perf_warnings", report.glErrors.perfWarnings}
    };
    j["total_gpu_ms"] = report.totalGpuMs;

    nlohmann::json passes = nlohmann::json::array();
    for (const auto& p : report.passTimings) {
        passes.push_back({
            {"name", p.name},
            {"last_ms", p.lastMs},
            {"smooth_ms", p.smoothMs}
        });
    }
    j["passes"] = passes;
    j["screenshots"] = report.screenshots;
    j["metrics"] = report.metrics;
    bool fluidClean = true;
    if (report.metrics.contains("fluid") && report.metrics["fluid"].contains("nan_cells")) {
        fluidClean = (report.metrics["fluid"]["nan_cells"].get<uint32_t>() == 0u);
    }
    j["passed"] = (report.glErrors.high == 0 && report.glErrors.medium == 0 && fluidClean);

    std::ofstream ofs(outputPath);
    if (!ofs.is_open()) {
        Logger::Instance().Error("Failed to open report output path: " + outputPath.string());
        return false;
    }
    ofs << j.dump(2) << "\n";
    Logger::Instance().Info("Wrote harness report: " + outputPath.string());
    return true;
}

} // namespace primordia::harness
