#include "render/VolumetricPass.hpp"

#include "core/Log.hpp"
#include "rhi/Bindings.hpp"

#include <algorithm>

namespace primordia::render {

bool VolumetricPass::Initialize(rhi::ShaderManager& shaders, int width, int height) {
    if (!shaders.RegisterCompute("volumetric_godrays", "compute/volumetric_godrays.comp")) {
        Logger::Instance().Error("Failed to compile volumetric_godrays compute shader");
        return false;
    }
    Allocate(width, height);
    initialized_ = true;
    return true;
}

void VolumetricPass::Allocate(int width, int height) {
    volW_ = std::max(width / 2, 32);
    volH_ = std::max(height / 2, 32);
    volTex_.Create(GL_TEXTURE_2D, "Tex_Volumetric_Godrays_HalfRes");
    volTex_.Storage2D(1, GL_RGBA16F, volW_, volH_);
    volTex_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    volTex_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    volTex_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    volTex_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void VolumetricPass::Resize(int width, int height) {
    if (!initialized_) return;
    int nw = std::max(width / 2, 32);
    int nh = std::max(height / 2, 32);
    if (nw == volW_ && nh == volH_) return;
    Allocate(width, height);
}

void VolumetricPass::Shutdown() {
    volTex_.Reset();
    initialized_ = false;
}

void VolumetricPass::Execute(GLuint gDepthTex, GLuint csmArrayTex, rhi::ShaderManager& shaders) {
    if (!initialized_) return;
    GLuint prog = shaders.Get("volumetric_godrays");
    if (prog == 0) return;

    glBindTextureUnit(rhi::kTexGDepth, gDepthTex);
    glBindTextureUnit(rhi::kTexCsmArray, csmArrayTex);
    glBindImageTexture(rhi::kImgSlot0, volTex_.Id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glUseProgram(prog);
    glDispatchCompute(static_cast<GLuint>((volW_ + 7) / 8), static_cast<GLuint>((volH_ + 7) / 8), 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
}

} // namespace primordia::render
