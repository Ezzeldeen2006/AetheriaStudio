#pragma once

#include <glad/glad.h>

#include <filesystem>

namespace primordia::harness {

// Reads an RGBA8 texture via DSA glGetTextureImage, vertically flips it, and writes PNG.
bool CaptureTextureRgba8ToPng(GLuint textureId, int width, int height, const std::filesystem::path& outputPath);

// Reads the currently bound default framebuffer (backbuffer) and writes PNG.
bool CaptureBackbufferToPng(int width, int height, const std::filesystem::path& outputPath);

} // namespace primordia::harness
