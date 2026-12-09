#pragma once

#include <cstdint>

namespace primordia::rhi {

// Single-source-of-truth OpenGL 4.6 binding slots.
// MUST remain synchronized 1:1 with shaders/common/bindings.glsl.
inline constexpr uint32_t kUboCamera    = 0;
inline constexpr uint32_t kUboLighting  = 1;
inline constexpr uint32_t kUboObject    = 2;
inline constexpr uint32_t kUboPostFx    = 3;
inline constexpr uint32_t kUboFluidSim  = 4;
inline constexpr uint32_t kUboBrush     = 5;

inline constexpr uint32_t kSsboSimMetrics     = 0;
inline constexpr uint32_t kSsboInstances      = 1;
inline constexpr uint32_t kSsboVisibleIndices = 2;
inline constexpr uint32_t kSsboDrawCmds       = 3;
inline constexpr uint32_t kSsboParticles      = 4;
inline constexpr uint32_t kSsboParticleMeta   = 5;
inline constexpr uint32_t kSsboProbes         = 6;
inline constexpr uint32_t kSsboAnimAgents     = 7;
inline constexpr uint32_t kSsboHelioBeams     = 8;

// Texture sampling units (0..23)
inline constexpr uint32_t kTexGAlbedo        = 0;
inline constexpr uint32_t kTexGNormal        = 1;
inline constexpr uint32_t kTexGEmissive      = 2;
inline constexpr uint32_t kTexGEntityId      = 3;
inline constexpr uint32_t kTexGDepth         = 4;
inline constexpr uint32_t kTexCsmArray       = 5;
inline constexpr uint32_t kTexHdrColor       = 6;
inline constexpr uint32_t kTexLdrColor       = 7;
inline constexpr uint32_t kTexBedrockH       = 8;
inline constexpr uint32_t kTexSandH          = 9;
inline constexpr uint32_t kTexObsidian       = 10;
inline constexpr uint32_t kTexWaterH         = 11;
inline constexpr uint32_t kTexWaterFlux      = 12;
inline constexpr uint32_t kTexWaterVel       = 13;
inline constexpr uint32_t kTexLavaHT         = 14;
inline constexpr uint32_t kTexLavaFlux       = 15;
inline constexpr uint32_t kTexLavaVel        = 16;
inline constexpr uint32_t kTexVegFireWet     = 17;
inline constexpr uint32_t kTexIrradianceCube = 18;
inline constexpr uint32_t kTexPrefilterCube  = 19;
inline constexpr uint32_t kTexBrdfLut        = 20;
inline constexpr uint32_t kTexGtao           = 21;
inline constexpr uint32_t kTexBloom          = 22;
inline constexpr uint32_t kTexSceneCopy      = 23;
inline constexpr uint32_t kTexVolumetric     = 24;
inline constexpr uint32_t kTexMinimap        = 25;

// Compute image units (0..7)
inline constexpr uint32_t kImgSlot0 = 0;
inline constexpr uint32_t kImgSlot1 = 1;
inline constexpr uint32_t kImgSlot2 = 2;
inline constexpr uint32_t kImgSlot3 = 3;
inline constexpr uint32_t kImgSlot4 = 4;
inline constexpr uint32_t kImgSlot5 = 5;
inline constexpr uint32_t kImgSlot6 = 6;
inline constexpr uint32_t kImgSlot7 = 7;

inline constexpr int kCsmCascadeCount  = 4;
inline constexpr int kCsmResolution    = 2048;
inline constexpr int kDefaultSimRes    = 512;
inline constexpr uint32_t kMaxParticles = 32768;

} // namespace primordia::rhi
