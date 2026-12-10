#include "rhi/GLContext.hpp"

#include "core/Log.hpp"

#include <sstream>

namespace primordia::rhi {

namespace {

void GlfwErrorCallback(int error, const char* description) {
    Logger::Instance().Error("GLFW error " + std::to_string(error) + ": " + (description ? description : "unknown"));
}

const char* SeverityName(GLenum severity) {
    switch (severity) {
        case GL_DEBUG_SEVERITY_HIGH:         return "HIGH";
        case GL_DEBUG_SEVERITY_MEDIUM:       return "MEDIUM";
        case GL_DEBUG_SEVERITY_LOW:          return "LOW";
        case GL_DEBUG_SEVERITY_NOTIFICATION: return "NOTIFY";
        default:                             return "UNKNOWN";
    }
}

const char* SourceName(GLenum source) {
    switch (source) {
        case GL_DEBUG_SOURCE_API:             return "API";
        case GL_DEBUG_SOURCE_WINDOW_SYSTEM:   return "WINDOW";
        case GL_DEBUG_SOURCE_SHADER_COMPILER: return "SHADER";
        case GL_DEBUG_SOURCE_THIRD_PARTY:     return "3RD_PARTY";
        case GL_DEBUG_SOURCE_APPLICATION:     return "APP";
        default:                              return "OTHER";
    }
}

const char* TypeName(GLenum type) {
    switch (type) {
        case GL_DEBUG_TYPE_ERROR:               return "ERROR";
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "DEPRECATED";
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  return "UB";
        case GL_DEBUG_TYPE_PORTABILITY:         return "PORTABILITY";
        case GL_DEBUG_TYPE_PERFORMANCE:         return "PERF";
        case GL_DEBUG_TYPE_MARKER:              return "MARKER";
        default:                                return "OTHER";
    }
}

} // namespace

GLContext::~GLContext() {
    Shutdown();
}

bool GLContext::Initialize(const AppConfig& config) {
    glfwSetErrorCallback(GlfwErrorCallback);
    if (!glfwInit()) {
        Logger::Instance().Error("Failed to initialize GLFW");
        return false;
    }
    glfwInitialized_ = true;

#ifndef NDEBUG
    const bool enableDebugCtx = true;
#else
    const bool enableDebugCtx = config.headless || config.glDebug;
#endif

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, enableDebugCtx ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_VISIBLE, config.headless ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);

    window_ = glfwCreateWindow(config.width, config.height, config.windowTitle.c_str(), nullptr, nullptr);
    if (!window_) {
        Logger::Instance().Error("Failed to create OpenGL 4.6 Core GLFW window");
        Shutdown();
        return false;
    }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval((config.vsync && !config.headless) ? 1 : 0);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        Logger::Instance().Error("Failed to initialize GLAD OpenGL 4.6 loader");
        Shutdown();
        return false;
    }

    auto safeStr = [](const GLubyte* s) { return s ? std::string(reinterpret_cast<const char*>(s)) : std::string("unknown"); };
    vendor_   = safeStr(glGetString(GL_VENDOR));
    renderer_ = safeStr(glGetString(GL_RENDERER));
    version_  = safeStr(glGetString(GL_VERSION));

    Logger::Instance().Info("OpenGL Vendor:   " + vendor_);
    Logger::Instance().Info("OpenGL Renderer: " + renderer_);
    Logger::Instance().Info("OpenGL Version:  " + version_);

    // Synchronous KHR_debug only in Debug / Headless / --gl-debug (avoids 20-40% Intel/AMD driver stall in Release!)
    if (enableDebugCtx) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(DebugCallback, this);
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
    }

    // Reversed-Z global clip control & single-encode sRGB discipline (GEMINI.md Rules #3, #6)
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glDepthRange(0.0, 1.0);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glDisable(GL_FRAMEBUFFER_SRGB);

    return true;
}

void GLContext::Shutdown() {
    if (window_) {
        glfwDestroyWindow(window_);
        window_ = nullptr;
    }
    if (glfwInitialized_) {
        glfwTerminate();
        glfwInitialized_ = false;
    }
}

bool GLContext::ShouldClose() const noexcept {
    return window_ == nullptr || glfwWindowShouldClose(window_) != 0;
}

void GLContext::PollEvents() const noexcept {
    glfwPollEvents();
}

void GLContext::SwapBuffers() const noexcept {
    if (window_) {
        glfwSwapBuffers(window_);
    }
}

int GLContext::FramebufferWidth() const noexcept {
    int w = 0;
    int h = 0;
    if (window_) {
        glfwGetFramebufferSize(window_, &w, &h);
    }
    return w;
}

int GLContext::FramebufferHeight() const noexcept {
    int w = 0;
    int h = 0;
    if (window_) {
        glfwGetFramebufferSize(window_, &w, &h);
    }
    return h;
}

GlErrorCounts GLContext::ErrorCounts() const noexcept {
    return GlErrorCounts{
        highErrors_.load(std::memory_order_relaxed),
        mediumErrors_.load(std::memory_order_relaxed),
        lowErrors_.load(std::memory_order_relaxed),
        perfWarnings_.load(std::memory_order_relaxed)
    };
}

void APIENTRY GLContext::DebugCallback(
    GLenum source,
    GLenum type,
    GLuint id,
    GLenum severity,
    GLsizei /*length*/,
    const GLchar* message,
    const void* userParam) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) {
        return;
    }

    auto* self = const_cast<GLContext*>(static_cast<const GLContext*>(userParam));
    if (self) {
        if (type == GL_DEBUG_TYPE_PERFORMANCE || type == GL_DEBUG_TYPE_MARKER ||
            type == GL_DEBUG_TYPE_PUSH_GROUP || type == GL_DEBUG_TYPE_POP_GROUP) {
            self->perfWarnings_.fetch_add(1, std::memory_order_relaxed);
        } else if (severity == GL_DEBUG_SEVERITY_HIGH) {
            self->highErrors_.fetch_add(1, std::memory_order_relaxed);
        } else if (severity == GL_DEBUG_SEVERITY_MEDIUM) {
            self->mediumErrors_.fetch_add(1, std::memory_order_relaxed);
        } else if (severity == GL_DEBUG_SEVERITY_LOW) {
            self->lowErrors_.fetch_add(1, std::memory_order_relaxed);
        }
    }

    std::ostringstream oss;
    oss << "[" << SeverityName(severity) << "][" << SourceName(source) << "][" << TypeName(type)
        << " id=" << id << "] " << (message ? message : "");
    Logger::Instance().GlDebug(oss.str());
}

} // namespace primordia::rhi
