#include "render/IBLBaker.hpp"

#include "core/Log.hpp"
#include "rhi/Bindings.hpp"
#include "rhi/GpuTypes.hpp"

#include <algorithm>
#include <cmath>

namespace primordia::render {

bool IBLBaker::Initialize(rhi::ShaderManager& shaders) {
    bool ok = true;
    ok &= shaders.RegisterCompute("ibl_sky_bake", "compute/sky_bake.comp");
    ok &= shaders.RegisterCompute("ibl_irradiance", "compute/irradiance.comp");
    ok &= shaders.RegisterCompute("ibl_prefilter", "compute/prefilter.comp");
    ok &= shaders.RegisterCompute("ibl_brdf_lut", "compute/brdf_lut.comp");
    if (!ok) {
        Logger::Instance().Error("IBLBaker compute shader compilation failed");
        return false;
    }

    skyCube_.Create(GL_TEXTURE_CUBE_MAP, "Tex_IBL_SkyCube");
    skyCube_.Storage2D(1, GL_RGBA16F, kSkySize, kSkySize);
    skyCube_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    skyCube_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    skyCube_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    skyCube_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    skyCube_.Parameteri(GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    irradianceCube_.Create(GL_TEXTURE_CUBE_MAP, "Tex_IBL_IrradianceCube");
    irradianceCube_.Storage2D(1, GL_RGBA16F, kIrradianceSize, kIrradianceSize);
    irradianceCube_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    irradianceCube_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    irradianceCube_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    irradianceCube_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    irradianceCube_.Parameteri(GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    prefilterCube_.Create(GL_TEXTURE_CUBE_MAP, "Tex_IBL_PrefilterCube");
    prefilterCube_.Storage2D(kPrefilterMips, GL_RGBA16F, kPrefilterSize, kPrefilterSize);
    prefilterCube_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    prefilterCube_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    prefilterCube_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    prefilterCube_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    prefilterCube_.Parameteri(GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    brdfLut_.Create(GL_TEXTURE_2D, "Tex_IBL_BRDF_LUT");
    brdfLut_.Storage2D(1, GL_RG16F, kBrdfLutSize, kBrdfLutSize);
    brdfLut_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    brdfLut_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    brdfLut_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    brdfLut_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Bake static Split-Sum BRDF LUT once at startup
    GLuint progLut = shaders.Get("ibl_brdf_lut");
    if (progLut != 0) {
        glBindImageTexture(rhi::kImgSlot0, brdfLut_.Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        glUseProgram(progLut);
        GLuint g = static_cast<GLuint>((kBrdfLutSize + 7) / 8);
        glDispatchCompute(g, g, 1);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    hasBaked_ = false;
    initialized_ = true;
    return true;
}

void IBLBaker::Shutdown() {
    skyCube_.Reset();
    irradianceCube_.Reset();
    prefilterCube_.Reset();
    brdfLut_.Reset();
    hasBaked_ = false;
    initialized_ = false;
}

void IBLBaker::BakeIfNeeded(const glm::vec3& sunDir, rhi::ShaderManager& shaders, rhi::Buffer& uboPostFx, bool force) {
    if (!initialized_) return;
    if (!force && hasBaked_ && glm::dot(sunDir, lastSunDir_) > 0.9992f) {
        return;
    }
    lastSunDir_ = sunDir;
    hasBaked_ = true;

    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 10, -1, "IBLBaker_SplitSum");

    // 1. Procedural Sky Cubemap (6 faces in parallel, layered = GL_TRUE!)
    if (GLuint prog = shaders.Get("ibl_sky_bake")) {
        glBindImageTexture(rhi::kImgSlot0, skyCube_.Id(), 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        glUseProgram(prog);
        GLuint g = static_cast<GLuint>((kSkySize + 7) / 8);
        glDispatchCompute(g, g, 6);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    // 2. Diffuse Irradiance Cubemap
    if (GLuint prog = shaders.Get("ibl_irradiance")) {
        glBindTextureUnit(rhi::kTexHdrColor, skyCube_.Id());
        glBindImageTexture(rhi::kImgSlot0, irradianceCube_.Id(), 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        glUseProgram(prog);
        GLuint g = static_cast<GLuint>((kIrradianceSize + 7) / 8);
        glDispatchCompute(g, g, 6);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    // 3. 5-Mip GGX Prefiltered Specular Cubemap (mip 0 direct copy, mips 1..4 GGX)
    if (GLuint prog = shaders.Get("ibl_prefilter")) {
        glBindTextureUnit(rhi::kTexHdrColor, skyCube_.Id());
        glUseProgram(prog);
        rhi::PostFxUBO ubo{};
        for (int mip = 0; mip < kPrefilterMips; ++mip) {
            int mipSize = std::max(1, kPrefilterSize >> mip);
            ubo.params.w = static_cast<float>(mip) / static_cast<float>(kPrefilterMips - 1);
            uboPostFx.SubData(0, sizeof(ubo), &ubo);

            glBindImageTexture(rhi::kImgSlot0, prefilterCube_.Id(), mip, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
            GLuint g = static_cast<GLuint>((mipSize + 7) / 8);
            glDispatchCompute(g, g, 6);
        }
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    glPopDebugGroup();
}

} // namespace primordia::render
