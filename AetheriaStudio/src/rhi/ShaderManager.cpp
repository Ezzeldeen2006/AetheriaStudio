#include "rhi/ShaderManager.hpp"

#include "core/Log.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace primordia::rhi {

ShaderManager::ShaderManager(std::filesystem::path shaderRoot)
    : shaderRoot_(std::move(shaderRoot)) {}

bool ShaderManager::RegisterGraphics(const std::string& name, const std::string& vertRelPath, const std::string& fragRelPath) {
    ProgramEntry entry;
    entry.name = name;
    entry.stages = {
        {GL_VERTEX_SHADER, vertRelPath},
        {GL_FRAGMENT_SHADER, fragRelPath}
    };
    bool ok = BuildEntry(entry);
    programs_[name] = std::move(entry);
    return ok;
}

bool ShaderManager::RegisterCompute(const std::string& name, const std::string& compRelPath) {
    ProgramEntry entry;
    entry.name = name;
    entry.stages = {
        {GL_COMPUTE_SHADER, compRelPath}
    };
    bool ok = BuildEntry(entry);
    programs_[name] = std::move(entry);
    return ok;
}

GLuint ShaderManager::Get(const std::string& name) const {
    auto it = programs_.find(name);
    if (it == programs_.end()) {
        return 0;
    }
    return it->second.program.Id();
}

int ShaderManager::HotReloadModified(bool forceAll) {
    int reloaded = 0;
    for (auto& [name, entry] : programs_) {
        if (forceAll || HasAnyFileChanged(entry)) {
            if (BuildEntry(entry)) {
                ++reloaded;
                ++reloadCount_;
                Logger::Instance().Shader("Hot-reloaded shader program '" + name + "'");
            } else {
                // Keep timestamps updated so we don't re-spam the same syntax error every frame
                CaptureTimestamps(entry);
                Logger::Instance().Error("Rollback kept previous valid shader for '" + name + "'");
            }
        }
    }
    return reloaded;
}

bool ShaderManager::PreprocessFile(
    const std::filesystem::path& absPath,
    std::string& outSource,
    std::vector<std::filesystem::path>& outDependencies,
    std::vector<std::filesystem::path>& includeStack,
    int depth) {
    if (depth > 16) {
        lastError_ = "Shader #include depth exceeded at " + absPath.string();
        Logger::Instance().Error(lastError_);
        return false;
    }

    std::error_code ec;
    auto canonical = std::filesystem::weakly_canonical(absPath, ec);
    if (std::find(includeStack.begin(), includeStack.end(), canonical) != includeStack.end()) {
        lastError_ = "Cyclic shader #include detected: " + canonical.string();
        Logger::Instance().Error(lastError_);
        return false;
    }

    std::ifstream file(canonical);
    if (!file.is_open()) {
        lastError_ = "Failed to open shader file: " + canonical.string();
        Logger::Instance().Error(lastError_);
        return false;
    }

    if (std::find(outDependencies.begin(), outDependencies.end(), canonical) == outDependencies.end()) {
        outDependencies.push_back(canonical);
    }

    includeStack.push_back(canonical);

    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        ++lineNumber;
        std::string trimmed = line;
        auto firstNonWs = trimmed.find_first_not_of(" \t\r");
        if (firstNonWs != std::string::npos) {
            trimmed = trimmed.substr(firstNonWs);
        }

        if (trimmed.rfind("#include", 0) == 0) {
            auto q1 = trimmed.find('"');
            auto q2 = (q1 != std::string::npos) ? trimmed.find('"', q1 + 1) : std::string::npos;
            if (q1 == std::string::npos || q2 == std::string::npos) {
                lastError_ = "Malformed #include at " + canonical.string() + ":" + std::to_string(lineNumber);
                Logger::Instance().Error(lastError_);
                includeStack.pop_back();
                return false;
            }
            std::string incRel = trimmed.substr(q1 + 1, q2 - q1 - 1);
            std::filesystem::path incPath = canonical.parent_path() / incRel;
            if (!std::filesystem::exists(incPath, ec)) {
                incPath = shaderRoot_ / incRel;
            }

            outSource += "// BEGIN INCLUDE: " + incRel + "\n#line 1\n";
            if (!PreprocessFile(incPath, outSource, outDependencies, includeStack, depth + 1)) {
                includeStack.pop_back();
                return false;
            }
            outSource += "\n// END INCLUDE: " + incRel + "\n#line " + std::to_string(lineNumber + 1) + "\n";
        } else {
            outSource += line + "\n";
        }
    }

    includeStack.pop_back();
    return true;
}

GLuint ShaderManager::CompileStage(GLenum stage, const std::string& source, const std::string& label, std::string& outLog) {
    GLuint shader = glCreateShader(stage);
    SetObjectLabel(GL_SHADER, shader, label);
    const char* srcPtr = source.c_str();
    glShaderSource(shader, 1, &srcPtr, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        GLint logLen = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLen);
        outLog.resize(static_cast<size_t>(std::max(logLen, 1)));
        glGetShaderInfoLog(shader, logLen, nullptr, outLog.data());
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool ShaderManager::BuildEntry(ProgramEntry& entry) {
    std::vector<GLuint> compiledStages;
    std::vector<std::filesystem::path> dependencies;

    auto cleanupStages = [&]() {
        for (GLuint s : compiledStages) {
            glDeleteShader(s);
        }
    };

    auto recordWatchedOnFailure = [&]() {
        if (!dependencies.empty()) {
            entry.watchedFiles = dependencies;
            CaptureTimestamps(entry);
        }
    };

    for (const auto& stageDesc : entry.stages) {
        std::filesystem::path absPath = shaderRoot_ / stageDesc.relativePath;
        std::string source;
        std::vector<std::filesystem::path> stack;
        if (!PreprocessFile(absPath, source, dependencies, stack, 0)) {
            recordWatchedOnFailure();
            cleanupStages();
            return false;
        }

        std::string log;
        GLuint shaderId = CompileStage(stageDesc.stage, source, entry.name + ":" + stageDesc.relativePath, log);
        if (shaderId == 0) {
            lastError_ = "Compile failed (" + stageDesc.relativePath + "):\n" + log;
            Logger::Instance().Error(lastError_);
            recordWatchedOnFailure();
            cleanupStages();
            return false;
        }
        compiledStages.push_back(shaderId);
    }

    // Link into temporary candidate handle; rollback-safe swap on success (GEMINI.md Rule #8)
    GLuint candidateId = glCreateProgram();
    for (GLuint s : compiledStages) {
        glAttachShader(candidateId, s);
    }
    glLinkProgram(candidateId);

    GLint linked = GL_FALSE;
    glGetProgramiv(candidateId, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLint logLen = 0;
        glGetProgramiv(candidateId, GL_INFO_LOG_LENGTH, &logLen);
        std::string log(static_cast<size_t>(std::max(logLen, 1)), '\0');
        glGetProgramInfoLog(candidateId, logLen, nullptr, log.data());
        lastError_ = "Link failed (" + entry.name + "):\n" + log;
        Logger::Instance().Error(lastError_);
        glDeleteProgram(candidateId);
        recordWatchedOnFailure();
        cleanupStages();
        return false;
    }

    for (GLuint s : compiledStages) {
        glDetachShader(candidateId, s);
    }
    cleanupStages();

    entry.program = Program(candidateId, "Program:" + entry.name);
    entry.watchedFiles = std::move(dependencies);
    CaptureTimestamps(entry);
    lastError_.clear();
    return true;
}

bool ShaderManager::HasAnyFileChanged(const ProgramEntry& entry) {
    std::error_code ec;
    for (const auto& p : entry.watchedFiles) {
        auto current = std::filesystem::last_write_time(p, ec);
        if (ec) continue;
        auto it = entry.timestamps.find(p.string());
        if (it == entry.timestamps.end() || it->second != current) {
            return true;
        }
    }
    return false;
}

void ShaderManager::CaptureTimestamps(ProgramEntry& entry) {
    std::error_code ec;
    entry.timestamps.clear();
    for (const auto& p : entry.watchedFiles) {
        auto t = std::filesystem::last_write_time(p, ec);
        if (!ec) {
            entry.timestamps[p.string()] = t;
        }
    }
}

} // namespace primordia::rhi
