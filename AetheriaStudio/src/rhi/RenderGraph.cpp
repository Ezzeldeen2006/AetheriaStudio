#include "rhi/RenderGraph.hpp"

#include <cstdint>

namespace primordia::rhi {

void RenderBlackboard::InitializeFallbacks() {
    auto create1x1 = [](Texture& tex, std::string_view label, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        tex.Create(GL_TEXTURE_2D, label);
        tex.Storage2D(1, GL_RGBA8, 1, 1);
        const uint8_t px[4] = {r, g, b, a};
        glTextureSubImage2D(tex.Id(), 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        tex.Parameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        tex.Parameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    };

    create1x1(fallbackBlack_, "Fallback_Black_1x1", 0, 0, 0, 255);
    create1x1(fallbackWhite_, "Fallback_White_1x1", 255, 255, 255, 255);
    create1x1(fallbackFlatNormal_, "Fallback_FlatNormal_1x1", 128, 128, 255, 255);
}

void RenderBlackboard::Shutdown() {
    textures_.clear();
    fallbackBlack_.Reset();
    fallbackWhite_.Reset();
    fallbackFlatNormal_.Reset();
}

GLuint RenderBlackboard::GetTexture(const std::string& name, GLuint fallback) const {
    auto it = textures_.find(name);
    if (it != textures_.end() && it->second != 0) {
        return it->second;
    }
    return fallback != 0 ? fallback : fallbackBlack_.Id();
}

void RenderGraph::AddPass(
    std::string name,
    std::function<bool()> isEnabled,
    std::function<void(RenderBlackboard&)> execute) {
    passes_.push_back(RenderPassNode{std::move(name), std::move(isEnabled), std::move(execute)});
}

void RenderGraph::Execute(RenderBlackboard& blackboard, GpuProfiler& profiler) {
    uint32_t groupId = 1;
    for (auto& pass : passes_) {
        if (pass.isEnabled && !pass.isEnabled()) {
            continue;
        }
        glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, groupId++, -1, pass.name.c_str());
        profiler.BeginPass(pass.name);
        pass.execute(blackboard);
        profiler.EndPass();
        glPopDebugGroup();
    }
}

} // namespace primordia::rhi
