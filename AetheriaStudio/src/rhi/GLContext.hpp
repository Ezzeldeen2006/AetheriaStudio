#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "core/Config.hpp"

#include <atomic>
#include <cstdint>
#include <string>

namespace primordia::rhi {

struct GlErrorCounts {
    uint32_t high = 0;
    uint32_t medium = 0;
    uint32_t low = 0;
    uint32_t perfWarnings = 0;
};

class GLContext {
public:
    GLContext() = default;
    ~GLContext();

    GLContext(const GLContext&) = delete;
    GLContext& operator=(const GLContext&) = delete;

    bool Initialize(const AppConfig& config);
    void Shutdown();

    bool ShouldClose() const noexcept;
    void PollEvents() const noexcept;
    void SwapBuffers() const noexcept;

    GLFWwindow* Window() const noexcept { return window_; }
    int FramebufferWidth() const noexcept;
    int FramebufferHeight() const noexcept;

    std::string Vendor() const { return vendor_; }
    std::string Renderer() const { return renderer_; }
    std::string Version() const { return version_; }
    GlErrorCounts ErrorCounts() const noexcept;

private:
    static void APIENTRY DebugCallback(
        GLenum source,
        GLenum type,
        GLuint id,
        GLenum severity,
        GLsizei length,
        const GLchar* message,
        const void* userParam);

    GLFWwindow* window_ = nullptr;
    bool glfwInitialized_ = false;

    std::string vendor_;
    std::string renderer_;
    std::string version_;

    std::atomic<uint32_t> highErrors_{0};
    std::atomic<uint32_t> mediumErrors_{0};
    std::atomic<uint32_t> lowErrors_{0};
    std::atomic<uint32_t> perfWarnings_{0};
};

} // namespace primordia::rhi
