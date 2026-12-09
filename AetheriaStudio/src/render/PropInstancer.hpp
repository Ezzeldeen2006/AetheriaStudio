#pragma once

#include "render/Mesh.hpp"
#include "rhi/GLHandles.hpp"
#include "rhi/GpuTypes.hpp"
#include "rhi/ShaderManager.hpp"
#include "sim/IslandGenerator.hpp"

#include <cstdint>
#include <vector>

namespace primordia::render {

// GPU-driven Multi-Draw Indirect (glMultiDrawElementsIndirect) foliage & rock renderer
// with per-frame compute frustum culling (GEMINI.md Rule #4: fixed drawcount = 3).
class PropInstancer {
public:
    static constexpr uint32_t kBucketCount = 3; // 0=Palm, 1=Bush, 2=BasaltRock
    static constexpr uint32_t kMaxPerBucket = 1024;
    static constexpr uint32_t kMaxTotalInstances = kBucketCount * kMaxPerBucket;

    bool Initialize(rhi::ShaderManager& shaders);
    void Shutdown();

    void BuildFromIsland(const sim::IslandHeightfield& hf);

    // Executes compute frustum culling into DrawCmdSSBO + VisibleIndicesSSBO
    void CullFrustum(rhi::ShaderManager& shaders);

    // Draws all visible instances in a single glMultiDrawElementsIndirect call
    void DrawGBuffer(rhi::ShaderManager& shaders, GLuint bedrockTex, GLuint sandTex, GLuint vegFireTex) const;
    void DrawCSM(rhi::ShaderManager& shaders, GLuint bedrockTex, GLuint sandTex, int cascadeIdx, rhi::Buffer& uboPostFx) const;

    uint32_t TotalInstanceCount() const noexcept { return totalInstances_; }
    uint32_t VisibleInstanceCount() const noexcept { return lastVisibleCount_; }

private:
    rhi::VertexArray vao_;
    rhi::Buffer vbo_;
    rhi::Buffer ibo_;
    rhi::Buffer ssboInstances_;
    rhi::Buffer ssboVisibleIndices_;
    rhi::Buffer ssboDrawCmds_;
    rhi::Buffer ssboBaseDrawCmds_;

    rhi::DrawElementsIndirectCmdTight baseCmds_[kBucketCount]{};
    uint32_t totalInstances_ = 0;
    mutable uint32_t lastVisibleCount_ = 0;
    bool initialized_ = false;
};

} // namespace primordia::render
