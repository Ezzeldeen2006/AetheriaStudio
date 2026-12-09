#include "render/PostFxPasses.hpp"

#include "core/Log.hpp"
#include "rhi/Bindings.hpp"
#include "rhi/GpuTypes.hpp"

#include <algorithm>

namespace primordia::render {

bool PostFxPasses::Initialize(rhi::ShaderManager& shaders, int width, int height) {
    bool ok = true;
    ok &= shaders.RegisterCompute("gtao_raw", "compute/gtao.comp");
    ok &= shaders.RegisterCompute("gtao_blur", "compute/gtao_blur.comp");
    ok &= shaders.RegisterGraphics("bloom_down", "render/fullscreen.vert", "render/bloom_down.frag");
    ok &= shaders.RegisterGraphics("bloom_up", "render/fullscreen.vert", "render/bloom_up.frag");
    if (!ok) {
        Logger::Instance().Error("PostFxPasses shader registration failed");
        return false;
    }

    Allocate(width, height);
    initialized_ = true;
    return true;
}

void PostFxPasses::Allocate(int width, int height) {
    width_ = std::max(width, 64);
    height_ = std::max(height, 64);
    aoW_ = std::max(width_ / 2, 32);
    aoH_ = std::max(height_ / 2, 32);

    gtaoRaw_.Create(GL_TEXTURE_2D, "Tex_GTAO_Raw");
    gtaoRaw_.Storage2D(1, GL_R8, aoW_, aoH_);
    gtaoRaw_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gtaoRaw_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gtaoRaw_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gtaoRaw_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    gtaoBlur_.Create(GL_TEXTURE_2D, "Tex_GTAO_Filtered");
    gtaoBlur_.Storage2D(1, GL_R8, aoW_, aoH_);
    gtaoBlur_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gtaoBlur_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gtaoBlur_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gtaoBlur_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    int mw = std::max(width_ / 2, 16);
    int mh = std::max(height_ / 2, 16);
    const GLenum drawBuf[1] = {GL_COLOR_ATTACHMENT0};
    for (int i = 0; i < kBloomMips; ++i) {
        mipWidths_[i] = mw;
        mipHeights_[i] = mh;
        bloomMips_[i].Create(GL_TEXTURE_2D, "Tex_Bloom_Mip" + std::to_string(i));
        bloomMips_[i].Storage2D(1, GL_R11F_G11F_B10F, mw, mh);
        bloomMips_[i].Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        bloomMips_[i].Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        bloomMips_[i].Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        bloomMips_[i].Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        bloomFbos_[i].Create("FBO_Bloom_Mip" + std::to_string(i));
        bloomFbos_[i].AttachTexture(GL_COLOR_ATTACHMENT0, bloomMips_[i].Id());
        glNamedFramebufferDrawBuffers(bloomFbos_[i].Id(), 1, drawBuf);

        mw = std::max(mw / 2, 4);
        mh = std::max(mh / 2, 4);
    }
}

void PostFxPasses::Resize(int width, int height) {
    if (!initialized_) return;
    width = std::max(width, 64);
    height = std::max(height, 64);
    if (width == width_ && height == height_) return;
    Allocate(width, height);
}

void PostFxPasses::Shutdown() {
    gtaoRaw_.Reset();
    gtaoBlur_.Reset();
    for (int i = 0; i < kBloomMips; ++i) {
        bloomFbos_[i].Reset();
        bloomMips_[i].Reset();
    }
    initialized_ = false;
}

void PostFxPasses::ExecuteGTAO(GLuint gDepthTex, GLuint gNormalTex, rhi::ShaderManager& shaders) {
    if (!initialized_) return;
    GLuint progRaw = shaders.Get("gtao_raw");
    GLuint progBlur = shaders.Get("gtao_blur");
    if (progRaw == 0 || progBlur == 0) return;

    const GLuint gx = static_cast<GLuint>((aoW_ + 7) / 8);
    const GLuint gy = static_cast<GLuint>((aoH_ + 7) / 8);

    glBindTextureUnit(rhi::kTexGDepth, gDepthTex);
    glBindTextureUnit(rhi::kTexGNormal, gNormalTex);
    glBindImageTexture(rhi::kImgSlot0, gtaoRaw_.Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R8);
    glUseProgram(progRaw);
    glDispatchCompute(gx, gy, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);

    glBindTextureUnit(rhi::kTexGtao, gtaoRaw_.Id());
    glBindImageTexture(rhi::kImgSlot0, gtaoBlur_.Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R8);
    glUseProgram(progBlur);
    glDispatchCompute(gx, gy, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
}

void PostFxPasses::ExecuteBloom(GLuint hdrColorTex, GLuint fullscreenVao, rhi::Buffer& uboPostFx, rhi::ShaderManager& shaders) {
    if (!initialized_) return;
    GLuint progDown = shaders.Get("bloom_down");
    GLuint progUp = shaders.Get("bloom_up");
    if (progDown == 0 || progUp == 0) return;

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(fullscreenVao);

    // 1. Progressive 13-tap downsample pyramid (Karis weighted on mip 0)
    glUseProgram(progDown);
    GLuint srcTex = hdrColorTex;
    rhi::PostFxUBO ubo{};
    for (int i = 0; i < kBloomMips; ++i) {
        ubo.params.w = static_cast<float>(i);
        uboPostFx.SubData(0, sizeof(ubo), &ubo);

        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbos_[i].Id());
        glViewport(0, 0, mipWidths_[i], mipHeights_[i]);
        glBindTextureUnit(rhi::kTexHdrColor, srcTex);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        srcTex = bloomMips_[i].Id();
    }

    // 2. Additive 3x3 tent upsample back to mip 0
    glUseProgram(progUp);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = kBloomMips - 1; i > 0; --i) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbos_[i - 1].Id());
        glViewport(0, 0, mipWidths_[i - 1], mipHeights_[i - 1]);
        glBindTextureUnit(rhi::kTexHdrColor, bloomMips_[i].Id());
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_BLEND);
}

} // namespace primordia::render
