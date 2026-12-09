#pragma once

#include "rhi/GLHandles.hpp"
#include "rhi/ShaderManager.hpp"

namespace primordia::render {

// Half-resolution shadow-aware Henyey-Greenstein Volumetric Sun Shafts & Atmospheric Haze.
class VolumetricPass {
public:
    bool Initialize(rhi::ShaderManager& shaders, int width, int height);
    void Resize(int width, int height);
    void Shutdown();

    void Execute(GLuint gDepthTex, GLuint csmArrayTex, rhi::ShaderManager& shaders);
    GLuint TextureId() const noexcept { return volTex_.Id(); }

private:
    void Allocate(int width, int height);

    int volW_ = 640;
    int volH_ = 360;
    rhi::Texture volTex_;
    bool initialized_ = false;
};

} // namespace primordia::render
