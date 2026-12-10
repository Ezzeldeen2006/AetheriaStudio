#include "render/PropInstancer.hpp"

#include "core/Log.hpp"
#include "rhi/Bindings.hpp"

#include <algorithm>
#include <cstddef>
#include <glm/gtc/matrix_transform.hpp>

namespace primordia::render {

bool PropInstancer::Initialize(rhi::ShaderManager& shaders) {
    bool ok = true;
    ok &= shaders.RegisterCompute("cull_indirect", "compute/cull_indirect.comp");
    ok &= shaders.RegisterGraphics("instanced_prop", "render/instanced_prop.vert", "render/gbuffer_mesh.frag");
    ok &= shaders.RegisterGraphics("instanced_csm", "render/instanced_csm.vert", "render/csm_depth.frag");
    if (!ok) {
        Logger::Instance().Error("PropInstancer shader registration failed");
        return false;
    }

    // Pack Palm Tree, Tropical Bush, and Basalt Rock into one unified VBO/IBO for single-call MDI
    MeshData buckets[kBucketCount] = {
        ProceduralMesh::BuildPalmTreeData(),
        ProceduralMesh::BuildTropicalBushData(),
        ProceduralMesh::BuildBasaltRockData()
    };

    std::vector<MeshVertex> allVerts;
    std::vector<uint32_t> allIndices;
    for (uint32_t b = 0; b < kBucketCount; ++b) {
        baseCmds_[b].count = static_cast<uint32_t>(buckets[b].indices.size());
        baseCmds_[b].instanceCount = 0u;
        baseCmds_[b].firstIndex = static_cast<uint32_t>(allIndices.size());
        baseCmds_[b].baseVertex = static_cast<int32_t>(allVerts.size());
        baseCmds_[b].baseInstance = b * kMaxPerBucket;

        allVerts.insert(allVerts.end(), buckets[b].vertices.begin(), buckets[b].vertices.end());
        allIndices.insert(allIndices.end(), buckets[b].indices.begin(), buckets[b].indices.end());
    }

    vao_.Create("VAO_MDI_FoliageRocks");
    vbo_.Create("VBO_MDI_FoliageRocks");
    ibo_.Create("IBO_MDI_FoliageRocks");

    vbo_.Storage(static_cast<GLsizeiptr>(allVerts.size() * sizeof(MeshVertex)), allVerts.data(), 0);
    ibo_.Storage(static_cast<GLsizeiptr>(allIndices.size() * sizeof(uint32_t)), allIndices.data(), 0);

    glVertexArrayVertexBuffer(vao_.Id(), 0, vbo_.Id(), 0, static_cast<GLsizei>(sizeof(MeshVertex)));
    glVertexArrayElementBuffer(vao_.Id(), ibo_.Id());

    glEnableVertexArrayAttrib(vao_.Id(), 0);
    glVertexArrayAttribFormat(vao_.Id(), 0, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, position)));
    glVertexArrayAttribBinding(vao_.Id(), 0, 0);

    glEnableVertexArrayAttrib(vao_.Id(), 1);
    glVertexArrayAttribFormat(vao_.Id(), 1, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, normal)));
    glVertexArrayAttribBinding(vao_.Id(), 1, 0);

    glEnableVertexArrayAttrib(vao_.Id(), 2);
    glVertexArrayAttribFormat(vao_.Id(), 2, 4, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, colorData)));
    glVertexArrayAttribBinding(vao_.Id(), 2, 0);

    ssboVisibleIndices_.Create("SSBO_MDI_VisibleIndices");
    ssboVisibleIndices_.Storage(static_cast<GLsizeiptr>(kMaxTotalInstances * sizeof(uint32_t)), nullptr, 0);

    // Pure device-local draw command buffers (reset via GPU-to-GPU copy -> zero driver perf warnings!)
    ssboBaseDrawCmds_.Create("SSBO_MDI_BaseDrawCmds");
    ssboBaseDrawCmds_.Storage(static_cast<GLsizeiptr>(kBucketCount * sizeof(rhi::DrawElementsIndirectCmdTight)), baseCmds_, 0);

    ssboDrawCmds_.Create("SSBO_MDI_DrawCmds");
    ssboDrawCmds_.Storage(static_cast<GLsizeiptr>(kBucketCount * sizeof(rhi::DrawElementsIndirectCmdTight)), baseCmds_, 0);

    initialized_ = true;
    return true;
}

void PropInstancer::Shutdown() {
    vao_.Reset();
    vbo_.Reset();
    ibo_.Reset();
    ssboInstances_.Reset();
    ssboVisibleIndices_.Reset();
    ssboDrawCmds_.Reset();
    ssboBaseDrawCmds_.Reset();
    totalInstances_ = 0;
    initialized_ = false;
}

void PropInstancer::BuildFromIsland(const sim::IslandHeightfield& hf) {
    if (!initialized_) return;

    std::vector<rhi::InstanceDataGPU> gpuInstances;
    gpuInstances.reserve(std::min<size_t>(hf.foliage.size(), kMaxTotalInstances));

    uint32_t bucketCounts[kBucketCount]{0, 0, 0};
    for (const auto& f : hf.foliage) {
        if (f.kind >= kBucketCount) continue;
        if (bucketCounts[f.kind] >= kMaxPerBucket) continue;
        ++bucketCounts[f.kind];

        glm::mat4 m = glm::translate(glm::mat4(1.0f), f.position);
        m = glm::rotate(m, f.yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(f.scale));

        float radius = (f.kind == 0u) ? 6.5f * f.scale : (f.kind == 1u ? 2.4f * f.scale : 2.2f * f.scale);
        glm::vec3 center = f.position + glm::vec3(0.0f, (f.kind == 0u) ? 4.0f * f.scale : 0.9f * f.scale, 0.0f);

        rhi::InstanceDataGPU inst{};
        inst.model = m;
        inst.boundsSphere = glm::vec4(center, radius);
        inst.colorParams = glm::vec4(1.0f, 1.0f, 1.0f, (f.kind == 2u) ? 0.78f : 0.62f);
        inst.meta = glm::uvec4(f.kind, 1000u + static_cast<uint32_t>(gpuInstances.size()), (f.kind < 2u) ? 1u : 0u, 0u);
        gpuInstances.push_back(inst);
    }

    totalInstances_ = static_cast<uint32_t>(gpuInstances.size());
    lastVisibleCount_ = totalInstances_;

    // Upload immutable GPU-resident instance buffer cleanly (mark unused slots boundsSphere.w = -1 so GPU cull skips them!)
    std::vector<rhi::InstanceDataGPU> padded(kMaxTotalInstances);
    for (size_t i = 0; i < padded.size(); ++i) {
        if (i < gpuInstances.size()) {
            padded[i] = gpuInstances[i];
        } else {
            padded[i].boundsSphere = glm::vec4(0.0f, 0.0f, 0.0f, -1.0f);
        }
    }
    ssboInstances_.Reset();
    ssboInstances_.Create("SSBO_MDI_Instances");
    ssboInstances_.Storage(static_cast<GLsizeiptr>(padded.size() * sizeof(rhi::InstanceDataGPU)), padded.data(), 0);
    Logger::Instance().Info("Uploaded " + std::to_string(totalInstances_) + " GPU MDI foliage/rock instances");
}

void PropInstancer::CullFrustum(rhi::ShaderManager& shaders) {
    if (!initialized_ || totalInstances_ == 0 || !ssboInstances_) return;
    GLuint prog = shaders.Get("cull_indirect");
    if (prog == 0) return;

    // GPU-to-GPU reset of instanceCount = 0 on all 3 indirect draw commands (zero CPU->GPU stall!)
    glCopyNamedBufferSubData(ssboBaseDrawCmds_.Id(), ssboDrawCmds_.Id(), 0, 0, sizeof(baseCmds_));
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboInstances, ssboInstances_.Id());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboVisibleIndices, ssboVisibleIndices_.Id());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboDrawCmds, ssboDrawCmds_.Id());

    glUseProgram(prog);
    GLuint groups = (totalInstances_ + 63u) / 64u;
    // Pass totalInstances in uniform binding? We encode active count cleanly by writing remaining slots boundsSphere.w = -1,
    // or dispatching exact groups with a clean bounds check via ssbo size / dispatch count.
    // Let's also guard beyond totalInstances by writing a sentinel or using uniform postParams.w.
    glDispatchCompute(groups, 1, 1);
    glMemoryBarrier(GL_COMMAND_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
}

void PropInstancer::DrawGBuffer(rhi::ShaderManager& shaders, GLuint bedrockTex, GLuint sandTex, GLuint vegFireTex) const {
    if (!initialized_ || totalInstances_ == 0) return;
    GLuint prog = shaders.Get("instanced_prop");
    if (prog == 0) return;

    glBindTextureUnit(rhi::kTexBedrockH, bedrockTex);
    glBindTextureUnit(rhi::kTexSandH, sandTex);
    glBindTextureUnit(rhi::kTexVegFireWet, vegFireTex);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboInstances, ssboInstances_.Id());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboVisibleIndices, ssboVisibleIndices_.Id());

    glUseProgram(prog);
    glBindVertexArray(vao_.Id());
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, ssboDrawCmds_.Id());
    glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, nullptr, kBucketCount, 0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
}

void PropInstancer::DrawCSM(rhi::ShaderManager& shaders, GLuint bedrockTex, GLuint sandTex, int cascadeIdx, rhi::Buffer& uboPostFx) const {
    if (!initialized_ || totalInstances_ == 0) return;
    GLuint prog = shaders.Get("instanced_csm");
    if (prog == 0) return;

    rhi::PostFxUBO sel{};
    sel.params.w = static_cast<float>(cascadeIdx);
    uboPostFx.SubData(0, sizeof(sel), &sel);

    glBindTextureUnit(rhi::kTexBedrockH, bedrockTex);
    glBindTextureUnit(rhi::kTexSandH, sandTex);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboInstances, ssboInstances_.Id());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboVisibleIndices, ssboVisibleIndices_.Id());

    glUseProgram(prog);
    glBindVertexArray(vao_.Id());
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, ssboDrawCmds_.Id());
    glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, nullptr, kBucketCount, 0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
}

} // namespace primordia::render
