#pragma once

#include <glad/glad.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace primordia::rhi {

inline void SetObjectLabel(GLenum identifier, GLuint id, std::string_view label) noexcept {
    if (id != 0 && !label.empty() && glObjectLabel != nullptr) {
        glObjectLabel(identifier, id, static_cast<GLsizei>(label.size()), label.data());
    }
}

class Buffer {
public:
    Buffer() = default;
    explicit Buffer(std::string_view label) noexcept { Create(label); }
    ~Buffer() { Reset(); }

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;

    Buffer(Buffer&& other) noexcept : id_(std::exchange(other.id_, 0)) {}
    Buffer& operator=(Buffer&& other) noexcept {
        if (this != &other) {
            Reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    void Create(std::string_view label) noexcept {
        Reset();
        glCreateBuffers(1, &id_);
        SetObjectLabel(GL_BUFFER, id_, label);
    }

    void Storage(GLsizeiptr size, const void* data, GLbitfield flags) noexcept {
        glNamedBufferStorage(id_, size, data, flags);
    }

    void SubData(GLintptr offset, GLsizeiptr size, const void* data) noexcept {
        glNamedBufferSubData(id_, offset, size, data);
    }

    void Reset() noexcept {
        if (id_ != 0) {
            glDeleteBuffers(1, &id_);
            id_ = 0;
        }
    }

    GLuint Id() const noexcept { return id_; }
    explicit operator bool() const noexcept { return id_ != 0; }

private:
    GLuint id_ = 0;
};

class Texture {
public:
    Texture() = default;
    Texture(GLenum target, std::string_view label) noexcept { Create(target, label); }
    ~Texture() { Reset(); }

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    Texture(Texture&& other) noexcept
        : id_(std::exchange(other.id_, 0)), target_(std::exchange(other.target_, 0)) {}
    Texture& operator=(Texture&& other) noexcept {
        if (this != &other) {
            Reset();
            id_ = std::exchange(other.id_, 0);
            target_ = std::exchange(other.target_, 0);
        }
        return *this;
    }

    void Create(GLenum target, std::string_view label) noexcept {
        Reset();
        target_ = target;
        glCreateTextures(target, 1, &id_);
        SetObjectLabel(GL_TEXTURE, id_, label);
    }

    void Storage2D(GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height) noexcept {
        glTextureStorage2D(id_, levels, internalFormat, width, height);
    }

    void Storage3D(GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLsizei depth) noexcept {
        glTextureStorage3D(id_, levels, internalFormat, width, height, depth);
    }

    void Parameteri(GLenum pname, GLint param) noexcept {
        glTextureParameteri(id_, pname, param);
    }

    void Parameterf(GLenum pname, GLfloat param) noexcept {
        glTextureParameterf(id_, pname, param);
    }

    void Parameterfv(GLenum pname, const GLfloat* params) noexcept {
        glTextureParameterfv(id_, pname, params);
    }

    void BindUnit(GLuint unit) const noexcept {
        glBindTextureUnit(unit, id_);
    }

    void Reset() noexcept {
        if (id_ != 0) {
            glDeleteTextures(1, &id_);
            id_ = 0;
            target_ = 0;
        }
    }

    GLuint Id() const noexcept { return id_; }
    GLenum Target() const noexcept { return target_; }
    explicit operator bool() const noexcept { return id_ != 0; }

private:
    GLuint id_ = 0;
    GLenum target_ = 0;
};

class Framebuffer {
public:
    Framebuffer() = default;
    explicit Framebuffer(std::string_view label) noexcept { Create(label); }
    ~Framebuffer() { Reset(); }

    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    Framebuffer(Framebuffer&& other) noexcept : id_(std::exchange(other.id_, 0)) {}
    Framebuffer& operator=(Framebuffer&& other) noexcept {
        if (this != &other) {
            Reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    void Create(std::string_view label) noexcept {
        Reset();
        glCreateFramebuffers(1, &id_);
        SetObjectLabel(GL_FRAMEBUFFER, id_, label);
    }

    void AttachTexture(GLenum attachment, GLuint texId, GLint level = 0) noexcept {
        glNamedFramebufferTexture(id_, attachment, texId, level);
    }

    void AttachTextureLayer(GLenum attachment, GLuint texId, GLint level, GLint layer) noexcept {
        glNamedFramebufferTextureLayer(id_, attachment, texId, level, layer);
    }

    bool IsComplete() const noexcept {
        return id_ != 0 && glCheckNamedFramebufferStatus(id_, GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }

    void Reset() noexcept {
        if (id_ != 0) {
            glDeleteFramebuffers(1, &id_);
            id_ = 0;
        }
    }

    GLuint Id() const noexcept { return id_; }
    explicit operator bool() const noexcept { return id_ != 0; }

private:
    GLuint id_ = 0;
};

class VertexArray {
public:
    VertexArray() = default;
    explicit VertexArray(std::string_view label) noexcept { Create(label); }
    ~VertexArray() { Reset(); }

    VertexArray(const VertexArray&) = delete;
    VertexArray& operator=(const VertexArray&) = delete;

    VertexArray(VertexArray&& other) noexcept : id_(std::exchange(other.id_, 0)) {}
    VertexArray& operator=(VertexArray&& other) noexcept {
        if (this != &other) {
            Reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    void Create(std::string_view label) noexcept {
        Reset();
        glCreateVertexArrays(1, &id_);
        SetObjectLabel(GL_VERTEX_ARRAY, id_, label);
    }

    void Reset() noexcept {
        if (id_ != 0) {
            glDeleteVertexArrays(1, &id_);
            id_ = 0;
        }
    }

    GLuint Id() const noexcept { return id_; }
    explicit operator bool() const noexcept { return id_ != 0; }

private:
    GLuint id_ = 0;
};

class Sampler {
public:
    Sampler() = default;
    explicit Sampler(std::string_view label) noexcept { Create(label); }
    ~Sampler() { Reset(); }

    Sampler(const Sampler&) = delete;
    Sampler& operator=(const Sampler&) = delete;

    Sampler(Sampler&& other) noexcept : id_(std::exchange(other.id_, 0)) {}
    Sampler& operator=(Sampler&& other) noexcept {
        if (this != &other) {
            Reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    void Create(std::string_view label) noexcept {
        Reset();
        glCreateSamplers(1, &id_);
        SetObjectLabel(GL_SAMPLER, id_, label);
    }

    void Reset() noexcept {
        if (id_ != 0) {
            glDeleteSamplers(1, &id_);
            id_ = 0;
        }
    }

    GLuint Id() const noexcept { return id_; }
    explicit operator bool() const noexcept { return id_ != 0; }

private:
    GLuint id_ = 0;
};

class Program {
public:
    Program() = default;
    explicit Program(GLuint existingId, std::string_view label = {}) noexcept : id_(existingId) {
        if (id_ != 0 && !label.empty()) {
            SetObjectLabel(GL_PROGRAM, id_, label);
        }
    }
    ~Program() { Reset(); }

    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    Program(Program&& other) noexcept : id_(std::exchange(other.id_, 0)) {}
    Program& operator=(Program&& other) noexcept {
        if (this != &other) {
            Reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    void Reset() noexcept {
        if (id_ != 0) {
            glDeleteProgram(id_);
            id_ = 0;
        }
    }

    GLuint Id() const noexcept { return id_; }
    explicit operator bool() const noexcept { return id_ != 0; }

private:
    GLuint id_ = 0;
};

class Query {
public:
    Query() = default;
    Query(GLenum target, std::string_view label) noexcept { Create(target, label); }
    ~Query() { Reset(); }

    Query(const Query&) = delete;
    Query& operator=(const Query&) = delete;

    Query(Query&& other) noexcept : id_(std::exchange(other.id_, 0)) {}
    Query& operator=(Query&& other) noexcept {
        if (this != &other) {
            Reset();
            id_ = std::exchange(other.id_, 0);
        }
        return *this;
    }

    void Create(GLenum target, std::string_view label) noexcept {
        Reset();
        glCreateQueries(target, 1, &id_);
        SetObjectLabel(GL_QUERY, id_, label);
    }

    void Reset() noexcept {
        if (id_ != 0) {
            glDeleteQueries(1, &id_);
            id_ = 0;
        }
    }

    GLuint Id() const noexcept { return id_; }
    explicit operator bool() const noexcept { return id_ != 0; }

private:
    GLuint id_ = 0;
};

} // namespace primordia::rhi
