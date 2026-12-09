#include "harness/FrameCapture.hpp"

#include "core/Log.hpp"

#include <vector>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace primordia::harness {

namespace {

bool WriteRgbaPngFlipped(const std::vector<unsigned char>& pixels, int width, int height, const std::filesystem::path& outputPath) {
    if (width <= 0 || height <= 0 || pixels.size() < static_cast<size_t>(width) * static_cast<size_t>(height) * 4u) {
        return false;
    }

    std::error_code ec;
    if (outputPath.has_parent_path()) {
        std::filesystem::create_directories(outputPath.parent_path(), ec);
    }

    stbi_flip_vertically_on_write(1);
    int ok = stbi_write_png(
        outputPath.string().c_str(),
        width,
        height,
        4,
        pixels.data(),
        width * 4);
    if (!ok) {
        Logger::Instance().Error("stbi_write_png failed for " + outputPath.string());
        return false;
    }
    Logger::Instance().Info("Captured screenshot: " + outputPath.string());
    return true;
}

} // namespace

bool CaptureTextureRgba8ToPng(GLuint textureId, int width, int height, const std::filesystem::path& outputPath) {
    if (textureId == 0 || width <= 0 || height <= 0) {
        return false;
    }
    const size_t byteSize = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    std::vector<unsigned char> pixels(byteSize, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTextureImage(textureId, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(byteSize), pixels.data());
    return WriteRgbaPngFlipped(pixels, width, height, outputPath);
}

bool CaptureBackbufferToPng(int width, int height, const std::filesystem::path& outputPath) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    const size_t byteSize = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    std::vector<unsigned char> pixels(byteSize, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return WriteRgbaPngFlipped(pixels, width, height, outputPath);
}

} // namespace primordia::harness
