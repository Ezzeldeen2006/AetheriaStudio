#pragma once

#include "rhi/GLHandles.hpp"
#include "rhi/ShaderManager.hpp"

#include <glm/glm.hpp>

namespace primordia::render {

// Parallel 6-face GPU Compute Split-Sum IBL baker (Procedural Sky -> Irradiance + 5-mip GGX Prefilter + BRDF LUT).
class IBLBaker {
public:
    bool Initialize(rhi::ShaderManager& shaders);
    void Shutdown();

    // Re-bakes sky, irradiance, and prefiltered specular cubemaps when sun direction changes.
    void BakeIfNeeded(const glm::vec3& sunDir, rhi::ShaderManager& shaders, rhi::Buffer& uboPostFx, bool force = false);

    GLuint SkyCubeId() const noexcept { return skyCube_.Id(); }
    GLuint IrradianceCubeId() const noexcept { return irradianceCube_.Id(); }
    GLuint PrefilterCubeId() const noexcept { return prefilterCube_.Id(); }
    GLuint BrdfLutId() const noexcept { return brdfLut_.Id(); }

private:
    static constexpr int kSkySize = 128;
    static constexpr int kIrradianceSize = 32;
    static constexpr int kPrefilterSize = 128;
    static constexpr int kPrefilterMips = 5;
    static constexpr int kBrdfLutSize = 256;

    rhi::Texture skyCube_;
    rhi::Texture irradianceCube_;
    rhi::Texture prefilterCube_;
    rhi::Texture brdfLut_;

    glm::vec3 lastSunDir_{0.0f, 1.0f, 0.0f};
    bool hasBaked_ = false;
    bool initialized_ = false;
};

} // namespace primordia::render
