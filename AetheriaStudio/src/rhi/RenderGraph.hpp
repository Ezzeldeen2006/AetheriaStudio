#pragma once

#include "rhi/GLHandles.hpp"
#include "rhi/GpuProfiler.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace primordia::rhi {

// Shared resource handle registry + pre-allocated 1x1 DSA fallback textures.
class RenderBlackboard {
public:
    void InitializeFallbacks();
    void Shutdown();

    void SetTexture(const std::string& name, GLuint id) { textures_[name] = id; }
    GLuint GetTexture(const std::string& name, GLuint fallback = 0) const;

    GLuint FallbackBlack() const noexcept { return fallbackBlack_.Id(); }
    GLuint FallbackWhite() const noexcept { return fallbackWhite_.Id(); }
    GLuint FallbackFlatNormal() const noexcept { return fallbackFlatNormal_.Id(); }

private:
    std::unordered_map<std::string, GLuint> textures_;
    Texture fallbackBlack_;
    Texture fallbackWhite_;
    Texture fallbackFlatNormal_;
};

struct RenderPassNode {
    std::string name;
    std::function<bool()> isEnabled;
    std::function<void(RenderBlackboard&)> execute;
};

class RenderGraph {
public:
    void Clear() { passes_.clear(); }
    void AddPass(std::string name, std::function<bool()> isEnabled, std::function<void(RenderBlackboard&)> execute);
    void Execute(RenderBlackboard& blackboard, GpuProfiler& profiler);

    const std::vector<RenderPassNode>& Passes() const noexcept { return passes_; }

private:
    std::vector<RenderPassNode> passes_;
};

} // namespace primordia::rhi
