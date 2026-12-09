#pragma once

#include "rhi/GLHandles.hpp"
#include "rhi/ShaderManager.hpp"

#include <array>

namespace primordia::render {

// Modular screen-space GTAO (half-res compute + bilateral blur) and
// Jorge Jimenez 6-mip Physically Based Bloom (GL_R11F_G11F_B10F with Karis mip 0).
class PostFxPasses {
public:
    static constexpr int kBloomMips = 6;

    bool Initialize(rhi::ShaderManager& shaders, int width, int height);
    void Resize(int width, int height);
    void Shutdown();

    void ExecuteGTAO(GLuint gDepthTex, GLuint gNormalTex, rhi::ShaderManager& shaders);
    void ExecuteBloom(GLuint hdrColorTex, GLuint fullscreenVao, rhi::Buffer& uboPostFx, rhi::ShaderManager& shaders);

    GLuint GtaoTextureId() const noexcept { return gtaoBlur_.Id(); }
    GLuint BloomTextureId() const noexcept { return bloomMips_[0].Id(); }

private:
    void Allocate(int width, int height);

    int width_ = 1280;
    int height_ = 720;
    int aoW_ = 640;
    int aoH_ = 360;

    rhi::Texture gtaoRaw_;
    rhi::Texture gtaoBlur_;

    std::array<rhi::Texture, kBloomMips> bloomMips_;
    std::array<rhi::Framebuffer, kBloomMips> bloomFbos_;
    std::array<int, kBloomMips> mipWidths_{};
    std::array<int, kBloomMips> mipHeights_{};
    bool initialized_ = false;
};

} // namespace primordia::render
