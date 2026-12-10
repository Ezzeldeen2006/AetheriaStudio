#pragma once

#include "rhi/GLHandles.hpp"

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace primordia::rhi {

struct ShaderStageDesc {
    GLenum stage = 0;
    std::string relativePath; // relative to shader root directory
};

class ShaderManager {
public:
    explicit ShaderManager(std::filesystem::path shaderRoot = "shaders");

    void SetShaderRoot(std::filesystem::path shaderRoot) { shaderRoot_ = std::move(shaderRoot); }
    const std::filesystem::path& ShaderRoot() const noexcept { return shaderRoot_; }
    void Shutdown() { programs_.clear(); }

    // Register and build a graphics or compute program. Returns true on initial success.
    bool RegisterGraphics(const std::string& name, const std::string& vertRelPath, const std::string& fragRelPath);
    bool RegisterCompute(const std::string& name, const std::string& compRelPath);

    // Get live OpenGL program ID (0 if never compiled successfully)
    GLuint Get(const std::string& name) const;

    // Poll filesystem timestamps and rollback-safely hot-reload modified shaders.
    // Returns number of programs successfully reloaded.
    int HotReloadModified(bool forceAll = false);

    int ReloadCount() const noexcept { return reloadCount_; }
    const std::string& LastError() const noexcept { return lastError_; }

private:
    struct ProgramEntry {
        std::string name;
        std::vector<ShaderStageDesc> stages;
        std::vector<std::filesystem::path> watchedFiles;
        std::unordered_map<std::string, std::filesystem::file_time_type> timestamps;
        Program program;
    };

    bool BuildEntry(ProgramEntry& entry);
    bool PreprocessFile(
        const std::filesystem::path& absPath,
        std::string& outSource,
        std::vector<std::filesystem::path>& outDependencies,
        std::vector<std::filesystem::path>& includeStack,
        int depth);
    static GLuint CompileStage(GLenum stage, const std::string& source, const std::string& label, std::string& outLog);
    static bool HasAnyFileChanged(const ProgramEntry& entry);
    static void CaptureTimestamps(ProgramEntry& entry);

    std::filesystem::path shaderRoot_;
    std::unordered_map<std::string, ProgramEntry> programs_;
    int reloadCount_ = 0;
    std::string lastError_;
};

} // namespace primordia::rhi
