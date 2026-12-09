#include "render/Mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>

namespace primordia::render {

namespace {

constexpr float kPi = 3.14159265359f;
constexpr float kTwoPi = 6.28318530718f;

void AppendBox(
    MeshData& dst,
    const glm::vec3& center,
    const glm::vec3& halfExtents,
    const glm::vec3& tint,
    float emissiveBoost = 0.0f,
    float yawRad = 0.0f) {
    struct FaceDef {
        glm::vec3 n;
        glm::vec3 p[4];
    };
    const float x = halfExtents.x;
    const float y = halfExtents.y;
    const float z = halfExtents.z;

    const FaceDef faces[6] = {
        {{ 0,  0,  1}, {{-x, -y,  z}, { x, -y,  z}, { x,  y,  z}, {-x,  y,  z}}},
        {{ 0,  0, -1}, {{ x, -y, -z}, {-x, -y, -z}, {-x,  y, -z}, { x,  y, -z}}},
        {{ 1,  0,  0}, {{ x, -y,  z}, { x, -y, -z}, { x,  y, -z}, { x,  y,  z}}},
        {{-1,  0,  0}, {{-x, -y, -z}, {-x, -y,  z}, {-x,  y,  z}, {-x,  y, -z}}},
        {{ 0,  1,  0}, {{-x,  y,  z}, { x,  y,  z}, { x,  y, -z}, {-x,  y, -z}}},
        {{ 0, -1,  0}, {{-x, -y, -z}, { x, -y, -z}, { x, -y,  z}, {-x, -y,  z}}}
    };

    const float c = std::cos(yawRad);
    const float s = std::sin(yawRad);
    auto rotY = [&](const glm::vec3& v) {
        return glm::vec3(v.x * c + v.z * s, v.y, -v.x * s + v.z * c);
    };

    for (const auto& f : faces) {
        uint32_t base = static_cast<uint32_t>(dst.vertices.size());
        glm::vec3 rn = rotY(f.n);
        for (int i = 0; i < 4; ++i) {
            dst.vertices.push_back(MeshVertex{center + rotY(f.p[i]), rn, glm::vec4(tint, emissiveBoost)});
        }
        dst.indices.push_back(base + 0);
        dst.indices.push_back(base + 1);
        dst.indices.push_back(base + 2);
        dst.indices.push_back(base + 0);
        dst.indices.push_back(base + 2);
        dst.indices.push_back(base + 3);
    }
}

void AppendFrustumPrism(
    MeshData& dst,
    int sides,
    const glm::vec3& baseOffset,
    const glm::vec3& topOffset,
    float rBottom,
    float rTop,
    const glm::vec3& tint,
    float emissiveBoost = 0.0f,
    bool capTop = true,
    bool capBottom = false) {
    for (int i = 0; i < sides; ++i) {
        float a0 = (static_cast<float>(i) / static_cast<float>(sides)) * kTwoPi;
        float a1 = (static_cast<float>(i + 1) / static_cast<float>(sides)) * kTwoPi;
        glm::vec3 b0 = baseOffset + glm::vec3(std::cos(a0) * rBottom, 0.0f, std::sin(a0) * rBottom);
        glm::vec3 b1 = baseOffset + glm::vec3(std::cos(a1) * rBottom, 0.0f, std::sin(a1) * rBottom);
        glm::vec3 t0 = topOffset  + glm::vec3(std::cos(a0) * rTop,    0.0f, std::sin(a0) * rTop);
        glm::vec3 t1 = topOffset  + glm::vec3(std::cos(a1) * rTop,    0.0f, std::sin(a1) * rTop);

        glm::vec3 n = glm::normalize(glm::cross(t0 - b0, b1 - b0));
        uint32_t base = static_cast<uint32_t>(dst.vertices.size());
        dst.vertices.push_back({b0, n, glm::vec4(tint, emissiveBoost)});
        dst.vertices.push_back({b1, n, glm::vec4(tint, emissiveBoost)});
        dst.vertices.push_back({t1, n, glm::vec4(tint, emissiveBoost)});
        dst.vertices.push_back({t0, n, glm::vec4(tint, emissiveBoost)});
        dst.indices.push_back(base + 0);
        dst.indices.push_back(base + 2);
        dst.indices.push_back(base + 1);
        dst.indices.push_back(base + 0);
        dst.indices.push_back(base + 3);
        dst.indices.push_back(base + 2);

        if (capTop && rTop > 1e-4f) {
            uint32_t tb = static_cast<uint32_t>(dst.vertices.size());
            dst.vertices.push_back({topOffset, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec4(tint, emissiveBoost)});
            dst.vertices.push_back({t0,        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec4(tint, emissiveBoost)});
            dst.vertices.push_back({t1,        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec4(tint, emissiveBoost)});
            dst.indices.push_back(tb + 0);
            dst.indices.push_back(tb + 2);
            dst.indices.push_back(tb + 1);
        }
        if (capBottom && rBottom > 1e-4f) {
            uint32_t bb = static_cast<uint32_t>(dst.vertices.size());
            dst.vertices.push_back({baseOffset, glm::vec3(0.0f, -1.0f, 0.0f), glm::vec4(tint, emissiveBoost)});
            dst.vertices.push_back({b0,         glm::vec3(0.0f, -1.0f, 0.0f), glm::vec4(tint, emissiveBoost)});
            dst.vertices.push_back({b1,         glm::vec3(0.0f, -1.0f, 0.0f), glm::vec4(tint, emissiveBoost)});
            dst.indices.push_back(bb + 0);
            dst.indices.push_back(bb + 1);
            dst.indices.push_back(bb + 2);
        }
    }
}

void AppendDoubleSidedQuad(
    MeshData& dst,
    const glm::vec3& p0,
    const glm::vec3& p1,
    const glm::vec3& p2,
    const glm::vec3& p3,
    const glm::vec3& tint,
    float dataA = 0.0f) {
    glm::vec3 n = glm::normalize(glm::cross(p1 - p0, p2 - p0));
    uint32_t b0 = static_cast<uint32_t>(dst.vertices.size());
    dst.vertices.push_back({p0, n, glm::vec4(tint, dataA)});
    dst.vertices.push_back({p1, n, glm::vec4(tint, dataA)});
    dst.vertices.push_back({p2, n, glm::vec4(tint, dataA)});
    dst.vertices.push_back({p3, n, glm::vec4(tint, dataA)});
    dst.indices.push_back(b0 + 0);
    dst.indices.push_back(b0 + 1);
    dst.indices.push_back(b0 + 2);
    dst.indices.push_back(b0 + 0);
    dst.indices.push_back(b0 + 2);
    dst.indices.push_back(b0 + 3);

    uint32_t b1 = static_cast<uint32_t>(dst.vertices.size());
    dst.vertices.push_back({p0, -n, glm::vec4(tint * 0.82f, dataA)});
    dst.vertices.push_back({p1, -n, glm::vec4(tint * 0.82f, dataA)});
    dst.vertices.push_back({p2, -n, glm::vec4(tint * 0.82f, dataA)});
    dst.vertices.push_back({p3, -n, glm::vec4(tint * 0.82f, dataA)});
    dst.indices.push_back(b1 + 0);
    dst.indices.push_back(b1 + 2);
    dst.indices.push_back(b1 + 1);
    dst.indices.push_back(b1 + 0);
    dst.indices.push_back(b1 + 3);
    dst.indices.push_back(b1 + 2);
}

void AppendOctaCrystal(
    MeshData& dst,
    const glm::vec3& center,
    float radius,
    float halfHeight,
    const glm::vec3& tint,
    float emissiveBoost) {
    glm::vec3 top = center + glm::vec3(0.0f, halfHeight, 0.0f);
    glm::vec3 bot = center - glm::vec3(0.0f, halfHeight, 0.0f);
    constexpr int kSides = 6;
    for (int i = 0; i < kSides; ++i) {
        float a0 = (static_cast<float>(i) / static_cast<float>(kSides)) * kTwoPi;
        float a1 = (static_cast<float>(i + 1) / static_cast<float>(kSides)) * kTwoPi;
        glm::vec3 v0 = center + glm::vec3(std::cos(a0) * radius, 0.0f, std::sin(a0) * radius);
        glm::vec3 v1 = center + glm::vec3(std::cos(a1) * radius, 0.0f, std::sin(a1) * radius);

        glm::vec3 nTop = glm::normalize(glm::cross(top - v0, v1 - v0));
        uint32_t bt = static_cast<uint32_t>(dst.vertices.size());
        dst.vertices.push_back({v0,  nTop, glm::vec4(tint, emissiveBoost)});
        dst.vertices.push_back({top, nTop, glm::vec4(tint, emissiveBoost)});
        dst.vertices.push_back({v1,  nTop, glm::vec4(tint, emissiveBoost)});
        dst.indices.push_back(bt + 0);
        dst.indices.push_back(bt + 1);
        dst.indices.push_back(bt + 2);

        glm::vec3 nBot = glm::normalize(glm::cross(v1 - v0, bot - v0));
        uint32_t bb = static_cast<uint32_t>(dst.vertices.size());
        dst.vertices.push_back({v0,  nBot, glm::vec4(tint, emissiveBoost)});
        dst.vertices.push_back({v1,  nBot, glm::vec4(tint, emissiveBoost)});
        dst.vertices.push_back({bot, nBot, glm::vec4(tint, emissiveBoost)});
        dst.indices.push_back(bb + 0);
        dst.indices.push_back(bb + 1);
        dst.indices.push_back(bb + 2);
    }
}

} // namespace

void ProceduralMesh::Upload(
    std::string_view label,
    const std::vector<MeshVertex>& vertices,
    const std::vector<uint32_t>& indices) {
    Reset();
    if (vertices.empty() || indices.empty()) return;

    std::string name(label);
    vao_.Create("VAO_" + name);
    vbo_.Create("VBO_" + name);
    ibo_.Create("IBO_" + name);

    vbo_.Storage(static_cast<GLsizeiptr>(vertices.size() * sizeof(MeshVertex)), vertices.data(), 0);
    ibo_.Storage(static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)), indices.data(), 0);

    glVertexArrayVertexBuffer(vao_.Id(), 0, vbo_.Id(), 0, static_cast<GLsizei>(sizeof(MeshVertex)));
    glVertexArrayElementBuffer(vao_.Id(), ibo_.Id());

    glEnableVertexArrayAttrib(vao_.Id(), 0);
    glVertexArrayAttribFormat(vao_.Id(), 0, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, position)));
    glVertexArrayAttribBinding(vao_.Id(), 0, 0);

    glEnableVertexArrayAttrib(vao_.Id(), 1);
    glVertexArrayAttribFormat(vao_.Id(), 1, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, normal)));
    glVertexArrayAttribBinding(vao_.Id(), 1, 0);

    glEnableVertexArrayAttrib(vao_.Id(), 2);
    glVertexArrayAttribFormat(vao_.Id(), 2, 4, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, colorData)));
    glVertexArrayAttribBinding(vao_.Id(), 2, 0);

    vertexCount_ = static_cast<uint32_t>(vertices.size());
    indexCount_ = static_cast<uint32_t>(indices.size());
    dynamicVbo_ = false;
}

void ProceduralMesh::UpdateDynamic(std::string_view label, const MeshData& data) {
    if (data.vertices.empty() || data.indices.empty()) {
        Reset();
        return;
    }
    if (dynamicVbo_ && vao_ && vertexCount_ == static_cast<uint32_t>(data.vertices.size()) &&
        indexCount_ == static_cast<uint32_t>(data.indices.size())) {
        vbo_.SubData(0, static_cast<GLsizeiptr>(data.vertices.size() * sizeof(MeshVertex)), data.vertices.data());
        return;
    }
    Reset();
    std::string name(label);
    vao_.Create("VAO_" + name);
    vbo_.Create("VBO_" + name);
    ibo_.Create("IBO_" + name);
    vbo_.Storage(static_cast<GLsizeiptr>(data.vertices.size() * sizeof(MeshVertex)), data.vertices.data(), GL_DYNAMIC_STORAGE_BIT);
    ibo_.Storage(static_cast<GLsizeiptr>(data.indices.size() * sizeof(uint32_t)), data.indices.data(), 0);
    glVertexArrayVertexBuffer(vao_.Id(), 0, vbo_.Id(), 0, static_cast<GLsizei>(sizeof(MeshVertex)));
    glVertexArrayElementBuffer(vao_.Id(), ibo_.Id());
    glEnableVertexArrayAttrib(vao_.Id(), 0);
    glVertexArrayAttribFormat(vao_.Id(), 0, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, position)));
    glVertexArrayAttribBinding(vao_.Id(), 0, 0);
    glEnableVertexArrayAttrib(vao_.Id(), 1);
    glVertexArrayAttribFormat(vao_.Id(), 1, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, normal)));
    glVertexArrayAttribBinding(vao_.Id(), 1, 0);
    glEnableVertexArrayAttrib(vao_.Id(), 2);
    glVertexArrayAttribFormat(vao_.Id(), 2, 4, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(MeshVertex, colorData)));
    glVertexArrayAttribBinding(vao_.Id(), 2, 0);
    vertexCount_ = static_cast<uint32_t>(data.vertices.size());
    indexCount_ = static_cast<uint32_t>(data.indices.size());
    dynamicVbo_ = true;
}

void ProceduralMesh::Draw() const noexcept {
    if (!Valid()) return;
    glBindVertexArray(vao_.Id());
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount_), GL_UNSIGNED_INT, nullptr);
}

void ProceduralMesh::DrawInstanced(uint32_t instanceCount) const noexcept {
    if (!Valid() || instanceCount == 0u) return;
    glBindVertexArray(vao_.Id());
    glDrawElementsInstanced(
        GL_TRIANGLES,
        static_cast<GLsizei>(indexCount_),
        GL_UNSIGNED_INT,
        nullptr,
        static_cast<GLsizei>(instanceCount));
}

void ProceduralMesh::Reset() noexcept {
    vao_.Reset();
    vbo_.Reset();
    ibo_.Reset();
    vertexCount_ = 0;
    indexCount_ = 0;
    dynamicVbo_ = false;
}

ProceduralMesh ProceduralMesh::CreatePlane(std::string_view label, float size, int subdivisions, const glm::vec3& tint) {
    ProceduralMesh mesh;
    const int res = std::max(subdivisions, 2);
    const float halfSize = size * 0.5f;
    const float step = size / static_cast<float>(res - 1);

    std::vector<MeshVertex> verts;
    verts.reserve(static_cast<size_t>(res) * static_cast<size_t>(res));
    for (int iz = 0; iz < res; ++iz) {
        float z = -halfSize + static_cast<float>(iz) * step;
        for (int ix = 0; ix < res; ++ix) {
            float x = -halfSize + static_cast<float>(ix) * step;
            verts.push_back({glm::vec3(x, 0.0f, z), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec4(tint, 0.0f)});
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(static_cast<size_t>(res - 1) * static_cast<size_t>(res - 1) * 6u);
    for (int iz = 0; iz < res - 1; ++iz) {
        for (int ix = 0; ix < res - 1; ++ix) {
            uint32_t i00 = static_cast<uint32_t>(iz * res + ix);
            uint32_t i10 = i00 + 1u;
            uint32_t i01 = i00 + static_cast<uint32_t>(res);
            uint32_t i11 = i01 + 1u;
            indices.push_back(i00);
            indices.push_back(i01);
            indices.push_back(i10);
            indices.push_back(i10);
            indices.push_back(i01);
            indices.push_back(i11);
        }
    }
    mesh.Upload(label, verts, indices);
    return mesh;
}

ProceduralMesh ProceduralMesh::CreateOceanSkirt(std::string_view label, float innerSize, float outerSize) {
    ProceduralMesh mesh;
    const float hIn = innerSize * 0.5f;
    const float hOut = outerSize * 0.5f;
    const glm::vec3 n(0.0f, 1.0f, 0.0f);
    const glm::vec4 c(1.0f, 1.0f, 1.0f, 0.0f);

    // Subdivided 12-ring x 24-segment concentric square ocean skirt for smooth swells & reflections
    constexpr int kRings = 12;
    constexpr int kSegs = 24;
    std::vector<MeshVertex> verts;
    std::vector<uint32_t> indices;
    verts.reserve((kRings + 1) * (kSegs + 1) * 4);
    indices.reserve(kRings * kSegs * 24);

    auto ringRadius = [&](int r) -> float {
        float t = static_cast<float>(r) / static_cast<float>(kRings);
        // Geometric-like easing: dense near the island rim, expanding smoothly to horizon
        float ease = t * t * (0.35f + 0.65f * t);
        return hIn + (hOut - hIn) * ease;
    };

    // 4 trapezoidal sectors around the square sim grid (North, South, West, East)
    for (int side = 0; side < 4; ++side) {
        uint32_t baseV = static_cast<uint32_t>(verts.size());
        for (int r = 0; r <= kRings; ++r) {
            float rad = ringRadius(r);
            for (int s = 0; s <= kSegs; ++s) {
                float u = (static_cast<float>(s) / static_cast<float>(kSegs)) * 2.0f - 1.0f; // [-1, 1]
                float x = 0.0f, z = 0.0f;
                if (side == 0)      { x =  u * rad; z = -rad; } // North
                else if (side == 1) { x = -u * rad; z =  rad; } // South
                else if (side == 2) { x = -rad;     z = -u * rad; } // West
                else                { x =  rad;     z =  u * rad; } // East
                verts.push_back({{x, 0.0f, z}, n, c});
            }
        }
        int stride = kSegs + 1;
        for (int r = 0; r < kRings; ++r) {
            for (int s = 0; s < kSegs; ++s) {
                uint32_t i00 = baseV + static_cast<uint32_t>(r * stride + s);
                uint32_t i10 = i00 + 1u;
                uint32_t i01 = i00 + static_cast<uint32_t>(stride);
                uint32_t i11 = i01 + 1u;
                indices.push_back(i00);
                indices.push_back(i10);
                indices.push_back(i01);
                indices.push_back(i10);
                indices.push_back(i11);
                indices.push_back(i01);
            }
        }
    }

    mesh.Upload(label, verts, indices);
    return mesh;
}

MeshData ProceduralMesh::BuildVillageHutData() {
    MeshData d;
    const glm::vec3 stoneCol(0.22f, 0.21f, 0.20f);
    const glm::vec3 wallCol(0.46f, 0.34f, 0.22f);
    const glm::vec3 reedBand(0.35f, 0.24f, 0.14f);
    const glm::vec3 timberCol(0.18f, 0.11f, 0.06f);
    const glm::vec3 thatchLow(0.50f, 0.35f, 0.14f);
    const glm::vec3 thatchMid(0.58f, 0.42f, 0.18f);
    const glm::vec3 thatchHigh(0.66f, 0.50f, 0.22f);
    const glm::vec3 hearthGlow(1.0f, 0.58f, 0.14f);
    const glm::vec3 maskBone(0.92f, 0.86f, 0.72f);

    // Stepped basalt foundation + front entry steps
    AppendFrustumPrism(d, 12, {0, -0.35f, 0}, {0, 0.55f, 0}, 3.35f, 3.00f, stoneCol);
    AppendBox(d, {0.0f, 0.20f, 3.15f}, {0.95f, 0.22f, 0.48f}, stoneCol);
    AppendBox(d, {0.0f, 0.45f, 2.75f}, {0.82f, 0.22f, 0.35f}, stoneCol);

    // Warm mud-plaster cylindrical walls + woven reed waist band
    AppendFrustumPrism(d, 12, {0, 0.55f, 0}, {0, 2.85f, 0}, 2.28f, 2.15f, wallCol);
    AppendFrustumPrism(d, 12, {0, 1.50f, 0}, {0, 1.85f, 0}, 2.32f, 2.30f, reedBand);

    // 8 sturdy outer timber verandah posts + protruding roof rafters
    for (int i = 0; i < 8; ++i) {
        float ang = (static_cast<float>(i) / 8.0f) * kTwoPi + 0.2f;
        glm::vec3 rad(std::cos(ang), 0.0f, std::sin(ang));
        glm::vec3 p = rad * 2.65f + glm::vec3(0, 0.50f, 0);
        AppendFrustumPrism(d, 6, p, p + glm::vec3(0, 2.15f, 0), 0.14f, 0.11f, timberCol);
        AppendFrustumPrism(d, 5, rad * 2.1f + glm::vec3(0, 2.65f, 0), rad * 3.75f + glm::vec3(0, 2.15f, 0), 0.07f, 0.05f, timberCol);
    }

    // Porch entry frame, glowing interior doorway lantern & carved tribal mask emblem above lintel
    AppendBox(d, {0.0f, 1.48f, 2.24f}, {0.68f, 0.94f, 0.24f}, timberCol);
    AppendBox(d, {0.0f, 1.42f, 2.40f}, {0.44f, 0.74f, 0.10f}, hearthGlow, 4.8f);
    AppendBox(d, {0.0f, 2.55f, 2.35f}, {0.28f, 0.34f, 0.12f}, maskBone);

    // 3-tier overhanging scalloped ribbed thatch roof + carved wooden finial spire
    AppendFrustumPrism(d, 14, {0, 2.22f, 0}, {0, 3.15f, 0}, 3.65f, 2.75f, thatchLow, 0.0f, false, true);
    AppendFrustumPrism(d, 14, {0, 2.95f, 0}, {0, 4.10f, 0}, 2.90f, 1.75f, thatchMid, 0.0f, false, true);
    AppendFrustumPrism(d, 14, {0, 3.92f, 0}, {0, 5.75f, 0}, 1.95f, 0.20f, thatchHigh, 0.0f, true, false);
    AppendFrustumPrism(d, 6,  {0, 5.65f, 0}, {0, 6.75f, 0}, 0.22f, 0.04f, timberCol);

    return d;
}

MeshData ProceduralMesh::BuildVillagePlazaData() {
    MeshData d;
    const glm::vec3 paverCol(0.26f, 0.24f, 0.22f);
    const glm::vec3 ringStone(0.18f, 0.17f, 0.18f);
    const glm::vec3 logCol(0.14f, 0.09f, 0.06f);
    const glm::vec3 fireCol(1.0f, 0.45f, 0.08f);
    const glm::vec3 bannerWood(0.24f, 0.15f, 0.08f);
    const glm::vec3 bannerClothA(0.86f, 0.30f, 0.12f);
    const glm::vec3 bannerClothB(0.92f, 0.68f, 0.20f);
    const glm::vec3 drumSkin(0.84f, 0.74f, 0.54f);

    // Wide low circular paved basalt plaza
    AppendFrustumPrism(d, 16, {0, -0.35f, 0}, {0, 0.22f, 0}, 10.6f, 10.2f, paverCol);

    // Central tribal hearth stone ring + crossed logs + glowing fire core
    for (int i = 0; i < 10; ++i) {
        float a = (static_cast<float>(i) / 10.0f) * kTwoPi;
        AppendBox(d, {std::cos(a) * 1.45f, 0.42f, std::sin(a) * 1.45f}, {0.34f, 0.24f, 0.26f}, ringStone, 0.0f, a);
    }
    AppendBox(d, {0, 0.36f, 0}, {0.85f, 0.14f, 0.16f}, logCol, 0.0f, 0.4f);
    AppendBox(d, {0, 0.42f, 0}, {0.85f, 0.14f, 0.16f}, logCol, 0.0f, -0.8f);
    AppendOctaCrystal(d, {0, 0.82f, 0}, 0.58f, 0.65f, fireCol, 7.5f);

    // 2 carved ceremonial tribal drums beside the fire
    for (int dr = 0; dr < 2; ++dr) {
        float da = 0.85f + static_cast<float>(dr) * 1.35f;
        glm::vec3 dp(std::cos(da) * 3.1f, 0.22f, std::sin(da) * 3.1f);
        AppendFrustumPrism(d, 8, dp, dp + glm::vec3(0, 1.05f, 0), 0.40f, 0.48f, bannerWood);
        AppendFrustumPrism(d, 8, dp + glm::vec3(0, 1.05f, 0), dp + glm::vec3(0, 1.15f, 0), 0.48f, 0.46f, drumSkin);
    }

    // Three tall tribal banner standards with twin cloth pennants around the plaza perimeter
    for (int i = 0; i < 3; ++i) {
        float a = (static_cast<float>(i) / 3.0f) * kTwoPi + 0.55f;
        glm::vec3 base(std::cos(a) * 8.4f, 0.15f, std::sin(a) * 8.4f);
        AppendFrustumPrism(d, 6, base, base + glm::vec3(0, 6.6f, 0), 0.15f, 0.08f, bannerWood);
        AppendBox(d, base + glm::vec3(0, 5.4f, 0), {0.06f, 1.15f, 0.68f}, bannerClothA, 0.18f, a);
        AppendBox(d, base + glm::vec3(0, 4.1f, 0), {0.05f, 0.72f, 0.48f}, bannerClothB, 0.18f, a + 0.25f);
    }
    return d;
}

MeshData ProceduralMesh::BuildWoodenPierData() {
    MeshData d;
    const glm::vec3 pilingCol(0.18f, 0.12f, 0.07f);
    const glm::vec3 plankCol(0.36f, 0.25f, 0.14f);
    const glm::vec3 lanternGlow(1.0f, 0.65f, 0.20f);

    // Longitudinal wooden pier extending +Z into the lagoon
    constexpr float kLen = 14.0f;
    constexpr float kHalfW = 1.9f;
    for (int i = 0; i < 5; ++i) {
        float z = static_cast<float>(i) * 3.2f;
        AppendFrustumPrism(d, 6, {-kHalfW + 0.25f, -3.2f, z}, {-kHalfW + 0.25f, 1.55f, z}, 0.19f, 0.17f, pilingCol);
        AppendFrustumPrism(d, 6, { kHalfW - 0.25f, -3.2f, z}, { kHalfW - 0.25f, 1.55f, z}, 0.19f, 0.17f, pilingCol);
    }
    // Side stringer beams
    AppendBox(d, {-kHalfW + 0.25f, 0.92f, kLen * 0.5f - 0.8f}, {0.14f, 0.16f, kLen * 0.5f}, pilingCol);
    AppendBox(d, { kHalfW - 0.25f, 0.92f, kLen * 0.5f - 0.8f}, {0.14f, 0.16f, kLen * 0.5f}, pilingCol);

    // Individual slightly varied deck planks
    for (int p = 0; p < 22; ++p) {
        float z = static_cast<float>(p) * 0.62f - 0.4f;
        float shade = 0.88f + 0.18f * std::sin(static_cast<float>(p) * 2.1f);
        AppendBox(d, {0.0f, 1.08f, z}, {kHalfW, 0.08f, 0.25f}, plankCol * shade);
    }
    // Pier-end glowing beacon lantern
    AppendFrustumPrism(d, 6, {kHalfW - 0.25f, 1.50f, 12.8f}, {kHalfW - 0.25f, 3.4f, 12.8f}, 0.10f, 0.08f, pilingCol);
    AppendOctaCrystal(d, {kHalfW - 0.25f, 3.65f, 12.8f}, 0.34f, 0.42f, lanternGlow, 6.0f);
    return d;
}

MeshData ProceduralMesh::BuildElementalTotemData(const glm::vec3& crystalColor) {
    MeshData d;
    const glm::vec3 darkBasalt(0.13f, 0.13f, 0.15f);
    const glm::vec3 carvedStone(0.24f, 0.23f, 0.25f);
    const glm::vec3 goldTrim(0.84f, 0.64f, 0.24f);

    // 3-tier octagonal stepped basalt sanctuary altar
    AppendFrustumPrism(d, 8, {0, -0.5f, 0}, {0, 0.65f, 0}, 5.6f, 5.1f, darkBasalt);
    AppendFrustumPrism(d, 8, {0,  0.65f, 0}, {0, 1.35f, 0}, 4.3f, 3.9f, carvedStone);
    AppendFrustumPrism(d, 8, {0,  1.35f, 0}, {0, 1.85f, 0}, 2.8f, 2.5f, goldTrim);

    // 3 sweeping curved obsidian rune arches rising around the floating core
    for (int i = 0; i < 3; ++i) {
        float ang = (static_cast<float>(i) / 3.0f) * kTwoPi;
        glm::vec3 radial(std::cos(ang), 0.0f, std::sin(ang));
        glm::vec3 p0 = radial * 3.4f + glm::vec3(0, 1.3f, 0);
        glm::vec3 p1 = radial * 3.8f + glm::vec3(0, 4.8f, 0);
        glm::vec3 p2 = radial * 2.5f + glm::vec3(0, 8.6f, 0);
        glm::vec3 p3 = radial * 0.9f + glm::vec3(0, 11.4f, 0);
        AppendFrustumPrism(d, 6, p0, p1, 0.68f, 0.56f, darkBasalt, 0.0f, false);
        AppendFrustumPrism(d, 6, p1, p2, 0.56f, 0.44f, carvedStone, 0.0f, false);
        AppendFrustumPrism(d, 6, p2, p3, 0.44f, 0.22f, darkBasalt, 0.0f, true);
        // Glowing rune gem inlaid in each arch
        AppendOctaCrystal(d, (p1 + p2) * 0.5f - radial * 0.25f, 0.32f, 0.55f, crystalColor, 5.0f);
    }

    // Levitating faceted glowing elemental core crystal hovering at altar heart!
    AppendOctaCrystal(d, {0.0f, 6.4f, 0.0f}, 1.35f, 2.35f, crystalColor, 8.5f);
    return d;
}

MeshData ProceduralMesh::BuildSphereData(float radius, int rings, int sectors, const glm::vec3& tint, float emissiveBoost) {
    MeshData d;
    for (int r = 0; r <= rings; ++r) {
        float phi = (static_cast<float>(r) / static_cast<float>(rings)) * kPi;
        for (int s = 0; s <= sectors; ++s) {
            float theta = (static_cast<float>(s) / static_cast<float>(sectors)) * kTwoPi;
            glm::vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            d.vertices.push_back({n * radius, n, glm::vec4(tint, emissiveBoost)});
        }
    }
    int stride = sectors + 1;
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < sectors; ++s) {
            uint32_t i00 = static_cast<uint32_t>(r * stride + s);
            uint32_t i10 = i00 + 1u;
            uint32_t i01 = i00 + static_cast<uint32_t>(stride);
            uint32_t i11 = i01 + 1u;
            d.indices.push_back(i00);
            d.indices.push_back(i01);
            d.indices.push_back(i10);
            d.indices.push_back(i10);
            d.indices.push_back(i01);
            d.indices.push_back(i11);
        }
    }
    return d;
}

MeshData ProceduralMesh::BuildPalmTreeData() {
    MeshData d;
    const glm::vec3 barkDark(0.22f, 0.14f, 0.08f);
    const glm::vec3 barkLight(0.31f, 0.21f, 0.12f);
    const glm::vec3 rachisCol(0.16f, 0.30f, 0.08f);
    const glm::vec3 frondRich(0.08f, 0.29f, 0.06f);
    const glm::vec3 frondMid(0.14f, 0.38f, 0.09f);
    const glm::vec3 frondTip(0.22f, 0.46f, 0.11f);
    const glm::vec3 coconutCol(0.24f, 0.13f, 0.05f);

    // Flared root buttress + gracefully curved 9-segment tapered ringed palm trunk
    constexpr int kSegs = 9;
    glm::vec3 pts[kSegs + 1];
    float radii[kSegs + 1];
    for (int i = 0; i <= kSegs; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSegs);
        float bend = t * t * 1.45f;
        pts[i] = glm::vec3(bend, t * 6.8f, bend * 0.28f);
        radii[i] = (i == 0) ? 0.36f : 0.24f * (1.0f - 0.58f * t);
    }
    for (int i = 0; i < kSegs; ++i) {
        glm::vec3 col = (i % 2 == 0) ? barkDark : barkLight;
        AppendFrustumPrism(d, 7, pts[i], pts[i + 1], radii[i], radii[i + 1], col, 0.0f, i == kSegs - 1);
    }

    const glm::vec3 crown = pts[kSegs];
    // Cluster of 4 coconuts beneath crown
    for (int c = 0; c < 4; ++c) {
        float a = (static_cast<float>(c) / 4.0f) * kTwoPi + 0.3f;
        AppendOctaCrystal(d, crown + glm::vec3(std::cos(a) * 0.34f, -0.34f, std::sin(a) * 0.34f), 0.22f, 0.24f, coconutCol, 0.0f);
    }

    // 9 sweeping 3D arched pinnate palm fronds (curved midrib + 9 angled leaflet blades per side!)
    constexpr int kFronds = 9;
    constexpr int kLeafPairs = 9;
    for (int f = 0; f < kFronds; ++f) {
        float ang = (static_cast<float>(f) / static_cast<float>(kFronds)) * kTwoPi + (f % 3) * 0.14f;
        glm::vec3 dir(std::cos(ang), 0.0f, std::sin(ang));
        glm::vec3 side(-dir.z, 0.0f, dir.x);
        float lenScale = (f % 2 == 0) ? 1.05f : 0.88f;
        float pitchUp  = (f % 3 == 0) ? 1.55f : 0.95f;

        auto frondSpine = [&](float u) -> glm::vec3 {
            float reach = u * 4.35f * lenScale;
            float archY = std::sin(u * 2.25f) * pitchUp - u * u * 1.95f;
            return crown + dir * reach + glm::vec3(0.0f, archY, 0.0f);
        };

        for (int lp = 0; lp < kLeafPairs; ++lp) {
            float u0 = static_cast<float>(lp) / static_cast<float>(kLeafPairs);
            float u1 = static_cast<float>(lp + 1) / static_cast<float>(kLeafPairs);
            float uMid = 0.5f * (u0 + u1);
            glm::vec3 p0 = frondSpine(u0);
            glm::vec3 p1 = frondSpine(u1);
            glm::vec3 pm = frondSpine(uMid);

            // Central midrib stem segment
            AppendDoubleSidedQuad(d, p0 - side * 0.05f, p0 + side * 0.05f, p1 + side * 0.04f, p1 - side * 0.04f, rachisCol, 1.0f);

            // Serrated V-angled left & right leaflet blades fanning outward & drooping!
            float bladeLen = (0.35f + 0.95f * std::sin(uMid * kPi)) * lenScale;
            float droopY = -0.22f - 0.35f * uMid;
            glm::vec3 lc = (lp < 4) ? frondRich : ((lp < 7) ? frondMid : frondTip);

            glm::vec3 tipL = pm - side * bladeLen + dir * (0.28f * bladeLen) + glm::vec3(0.0f, droopY, 0.0f);
            glm::vec3 tipR = pm + side * bladeLen + dir * (0.28f * bladeLen) + glm::vec3(0.0f, droopY, 0.0f);
            AppendDoubleSidedQuad(d, p0, p1, tipL + dir * 0.10f, tipL - dir * 0.10f, lc, 1.0f);
            AppendDoubleSidedQuad(d, p1, p0, tipR - dir * 0.10f, tipR + dir * 0.10f, lc, 1.0f);
        }
    }
    return d;
}

MeshData ProceduralMesh::BuildTropicalBushData() {
    MeshData d;
    const glm::vec3 leafBase(0.06f, 0.22f, 0.05f);
    const glm::vec3 leafMid(0.12f, 0.34f, 0.07f);
    const glm::vec3 leafTip(0.20f, 0.44f, 0.10f);
    const glm::vec3 blossomCol(0.95f, 0.34f, 0.18f);

    // Two-tier rosette of 14 gracefully arching tropical fern fronds
    constexpr int kLeaves = 14;
    for (int i = 0; i < kLeaves; ++i) {
        bool upper = (i >= 8);
        float ang = (static_cast<float>(i) / static_cast<float>(upper ? 6 : 8)) * kTwoPi + (upper ? 0.35f : 0.0f);
        glm::vec3 dir(std::cos(ang), 0.0f, std::sin(ang));
        glm::vec3 side(-dir.z, 0.0f, dir.x);
        float h = upper ? 1.55f : 1.05f;
        float r = upper ? 1.25f : 1.75f;

        glm::vec3 p0(0.0f, 0.05f, 0.0f);
        glm::vec3 p1 = dir * (r * 0.45f) + glm::vec3(0.0f, h * 0.88f, 0.0f);
        glm::vec3 p2 = dir * (r * 0.80f) + glm::vec3(0.0f, h * 0.72f, 0.0f);
        glm::vec3 p3 = dir * r + glm::vec3(0.0f, h * 0.28f, 0.0f);
        AppendDoubleSidedQuad(d, p0 - side * 0.08f, p0 + side * 0.08f, p1 + side * 0.36f, p1 - side * 0.36f, leafBase, 1.0f);
        AppendDoubleSidedQuad(d, p1 - side * 0.36f, p1 + side * 0.36f, p2 + side * 0.28f, p2 - side * 0.28f, leafMid, 1.0f);
        AppendDoubleSidedQuad(d, p2 - side * 0.28f, p2 + side * 0.28f, p3 + side * 0.04f, p3 - side * 0.04f, leafTip, 1.0f);
    }
    // 3 small tropical hibiscus blossoms
    for (int b = 0; b < 3; ++b) {
        float a = (static_cast<float>(b) / 3.0f) * kTwoPi + 0.5f;
        AppendOctaCrystal(d, glm::vec3(std::cos(a) * 0.52f, 1.15f, std::sin(a) * 0.52f), 0.16f, 0.18f, blossomCol, 0.0f);
    }
    return d;
}

MeshData ProceduralMesh::BuildBasaltRockData() {
    MeshData d;
    auto addBoulder = [&](const glm::vec3& offset, const glm::vec3& scale, float phase) {
        constexpr int kRings = 5;
        constexpr int kSectors = 8;
        std::vector<glm::vec3> pts;
        pts.reserve((kRings + 1) * (kSectors + 1));
        for (int r = 0; r <= kRings; ++r) {
            float phi = (static_cast<float>(r) / static_cast<float>(kRings)) * kPi;
            for (int s = 0; s <= kSectors; ++s) {
                float theta = (static_cast<float>(s) / static_cast<float>(kSectors)) * kTwoPi;
                glm::vec3 dir(std::sin(phi) * std::cos(theta), std::cos(phi) * 0.78f, std::sin(phi) * std::sin(theta));
                float jag = 0.76f + 0.36f * std::sin(dir.x * 4.5f + phase) * std::cos(dir.y * 5.2f + dir.z * 3.1f);
                glm::vec3 p = dir * jag * scale;
                p.y = std::max(p.y, -0.55f * scale.y);
                pts.push_back(offset + p + glm::vec3(0.0f, 0.55f * scale.y, 0.0f));
            }
        }
        int stride = kSectors + 1;
        const glm::vec3 basaltCol(0.16f, 0.145f, 0.135f);
        const glm::vec3 mossCol(0.11f, 0.15f, 0.08f);
        for (int r = 0; r < kRings; ++r) {
            for (int s = 0; s < kSectors; ++s) {
                const glm::vec3& p00 = pts[r * stride + s];
                const glm::vec3& p10 = pts[r * stride + s + 1];
                const glm::vec3& p01 = pts[(r + 1) * stride + s];
                const glm::vec3& p11 = pts[(r + 1) * stride + s + 1];
                auto addTri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
                    glm::vec3 cr = glm::cross(b - a, c - a);
                    if (glm::dot(cr, cr) < 1e-8f) return;
                    glm::vec3 n = glm::normalize(cr);
                    uint32_t base = static_cast<uint32_t>(d.vertices.size());
                    glm::vec3 col = glm::mix(basaltCol, mossCol, std::clamp((n.y - 0.55f) * 1.5f, 0.0f, 0.55f));
                    d.vertices.push_back({a, n, glm::vec4(col, 0.0f)});
                    d.vertices.push_back({b, n, glm::vec4(col, 0.0f)});
                    d.vertices.push_back({c, n, glm::vec4(col, 0.0f)});
                    d.indices.push_back(base + 0); d.indices.push_back(base + 1); d.indices.push_back(base + 2);
                };
                addTri(p00, p10, p01);
                addTri(p10, p11, p01);
            }
        }
    };
    addBoulder({0.0f, 0.0f, 0.0f}, {1.45f, 1.35f, 1.35f}, 0.7f);
    addBoulder({1.15f, -0.05f, 0.65f}, {0.85f, 0.72f, 0.80f}, 2.4f);
    addBoulder({-0.95f, -0.08f, -0.55f}, {0.72f, 0.65f, 0.78f}, 4.1f);
    return d;
}

ProceduralMesh ProceduralMesh::CreateVillageHut(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildVillageHutData()); return m;
}
ProceduralMesh ProceduralMesh::CreateVillagePlaza(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildVillagePlazaData()); return m;
}
ProceduralMesh ProceduralMesh::CreateWoodenPier(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildWoodenPierData()); return m;
}
ProceduralMesh ProceduralMesh::CreateElementalTotem(std::string_view label, const glm::vec3& crystalColor) {
    ProceduralMesh m; m.Upload(label, BuildElementalTotemData(crystalColor)); return m;
}
ProceduralMesh ProceduralMesh::CreateTotemAltarOnly(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildTotemAltarOnlyData()); return m;
}
ProceduralMesh ProceduralMesh::CreateTotemCrystal(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildTotemCrystalData()); return m;
}
ProceduralMesh ProceduralMesh::CreateTribalVillager(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildTribalVillagerData()); return m;
}
ProceduralMesh ProceduralMesh::CreateOutriggerCanoe(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildOutriggerCanoeData()); return m;
}
ProceduralMesh ProceduralMesh::CreateSeabird(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildSeabirdData()); return m;
}
ProceduralMesh ProceduralMesh::CreateLightBeamCylinder(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildLightBeamCylinderData()); return m;
}
ProceduralMesh ProceduralMesh::CreateSphere(std::string_view label, float radius, int rings, int sectors, const glm::vec3& tint, float emissiveBoost) {
    ProceduralMesh m; m.Upload(label, BuildSphereData(radius, rings, sectors, tint, emissiveBoost)); return m;
}

MeshData ProceduralMesh::BuildTotemAltarOnlyData() {
    MeshData d = BuildElementalTotemData(glm::vec3(0.25f, 0.85f, 1.0f));
    // Remove last crystal vertices/indices (6 sides * 2 tris * 3 verts = 36 verts, 36 indices)
    if (d.vertices.size() >= 36 && d.indices.size() >= 36) {
        d.vertices.resize(d.vertices.size() - 36);
        d.indices.resize(d.indices.size() - 36);
    }
    return d;
}

MeshData ProceduralMesh::BuildTotemCrystalData() {
    MeshData d;
    // Centered at origin so agent_anim.vert spins & bobs it at posYaw.xyz
    AppendOctaCrystal(d, {0.0f, 0.0f, 0.0f}, 1.35f, 2.35f, glm::vec3(1.0f), 6.0f);
    return d;
}

MeshData ProceduralMesh::BuildTribalVillagerData() {
    MeshData d;
    // partId stored cleanly in colorData.a:
    //   0 = tunic/skirt/cape, 1 = carved mask/head, 2 = legL, 3 = legR, 4 = armL, 5 = armR + staff, 6 = torchFlame
    const glm::vec3 skinCol(0.40f, 0.23f, 0.14f);
    const glm::vec3 tunicCol(0.95f, 0.90f, 0.82f); // tinted by tribe/totem color in shader!
    const glm::vec3 skirtCol(0.58f, 0.44f, 0.22f);
    const glm::vec3 maskBone(0.95f, 0.90f, 0.78f); // Iconic From-Dust carved bone/wood mask!
    const glm::vec3 maskEye(0.08f, 0.06f, 0.05f);
    const glm::vec3 maskGold(0.96f, 0.70f, 0.24f);
    const glm::vec3 woodCol(0.22f, 0.13f, 0.07f);
    const glm::vec3 flameCol(1.00f, 0.58f, 0.12f);

    // Tapered cylindrical legs (partId 2 = Left, 3 = Right)
    AppendFrustumPrism(d, 7, {-0.18f, 0.0f, 0.0f}, {-0.18f, 0.82f, 0.0f}, 0.10f, 0.14f, skinCol, 2.0f);
    AppendFrustumPrism(d, 7, { 0.18f, 0.0f, 0.0f}, { 0.18f, 0.82f, 0.0f}, 0.10f, 0.14f, skinCol, 3.0f);

    // Woven grass skirt + torso tunic + flowing tribal cape (partId 0)
    AppendFrustumPrism(d, 10, {0.0f, 0.62f, 0.0f}, {0.0f, 1.02f, 0.0f}, 0.44f, 0.34f, skirtCol, 0.0f, true, true);
    AppendFrustumPrism(d, 10, {0.0f, 0.98f, 0.0f}, {0.0f, 1.72f, 0.0f}, 0.34f, 0.29f, tunicCol, 0.0f, true, true);
    AppendBox(d, {0.0f, 1.24f, -0.25f}, {0.26f, 0.50f, 0.05f}, tunicCol, 0.0f);

    // Iconic Sculpted Oval Carved White-Bone Tribal Mask + Eye Slits + Sweeping Horns (partId 1)
    AppendFrustumPrism(d, 10, {0.0f, 1.74f, 0.04f}, {0.0f, 2.34f, 0.06f}, 0.22f, 0.28f, maskBone, 1.0f);
    AppendBox(d, {-0.10f, 2.08f, 0.29f}, {0.07f, 0.04f, 0.03f}, maskEye, 1.0f);
    AppendBox(d, { 0.10f, 2.08f, 0.29f}, {0.07f, 0.04f, 0.03f}, maskEye, 1.0f);
    AppendFrustumPrism(d, 6, {-0.16f, 2.32f, 0.04f}, {-0.34f, 2.74f, -0.06f}, 0.06f, 0.02f, maskGold, 1.0f);
    AppendFrustumPrism(d, 6, { 0.16f, 2.32f, 0.04f}, { 0.34f, 2.74f, -0.06f}, 0.06f, 0.02f, maskGold, 1.0f);

    // Tapered Left Arm (partId 4)
    AppendFrustumPrism(d, 6, {-0.38f, 1.56f, 0.02f}, {-0.46f, 0.98f, 0.06f}, 0.10f, 0.08f, skinCol, 4.0f);

    // Tapered Right Arm + Crooked Shaman Ritual Staff (partId 5) + Woven Torch Flame (partId 6)
    AppendFrustumPrism(d, 6, {0.38f, 1.56f, 0.04f}, {0.48f, 1.08f, 0.12f}, 0.10f, 0.08f, skinCol, 5.0f);
    AppendFrustumPrism(d, 6, {0.52f, 0.90f, 0.14f}, {0.56f, 2.70f, 0.20f}, 0.055f, 0.045f, woodCol, 5.0f);
    AppendOctaCrystal(d, {0.56f, 2.92f, 0.20f}, 0.22f, 0.34f, flameCol, 6.0f);

    return d;
}

MeshData ProceduralMesh::BuildOutriggerCanoeData() {
    MeshData d;
    const glm::vec3 hullCol(0.32f, 0.18f, 0.09f);
    const glm::vec3 poleCol(0.46f, 0.32f, 0.18f);
    const glm::vec3 sailCol(0.92f, 0.86f, 0.72f);

    // Sleek Polynesian main canoe hull (aligned along Z)
    AppendBox(d, {0.0f, 0.20f,  0.0f}, {0.55f, 0.32f, 3.2f}, hullCol, 0.0f);
    AppendBox(d, {0.0f, 0.42f,  3.5f}, {0.22f, 0.26f, 0.9f}, hullCol, 0.0f);
    AppendBox(d, {0.0f, 0.42f, -3.5f}, {0.22f, 0.26f, 0.9f}, hullCol, 0.0f);

    // Outrigger cross-booms & buoyant ama pontoon
    AppendBox(d, {1.15f, 0.48f,  1.2f}, {1.2f, 0.07f, 0.09f}, poleCol, 0.0f);
    AppendBox(d, {1.15f, 0.48f, -1.2f}, {1.2f, 0.07f, 0.09f}, poleCol, 0.0f);
    AppendBox(d, {2.25f, 0.16f,  0.0f}, {0.20f, 0.18f, 2.6f}, poleCol, 0.0f);

    // Mast & crab-claw woven triangular sail
    AppendBox(d, {0.0f, 2.4f, 0.2f}, {0.08f, 2.2f, 0.08f}, poleCol, 0.0f);
    AppendDoubleSidedQuad(
        d,
        {0.0f, 1.0f,  0.2f},
        {0.0f, 4.4f,  0.2f},
        {0.0f, 3.5f, -2.2f},
        {0.0f, 1.2f, -1.7f},
        sailCol, 0.0f);

    return d;
}

MeshData ProceduralMesh::BuildSeabirdData() {
    MeshData d;
    const glm::vec3 bodyCol(0.96f, 0.95f, 0.92f);
    const glm::vec3 wingCol(0.88f, 0.90f, 0.94f);
    const glm::vec3 beakCol(0.95f, 0.58f, 0.14f);

    // Sleek body + beak (partId = 0)
    AppendBox(d, {0.0f, 0.0f, 0.0f},  {0.18f, 0.14f, 0.65f}, bodyCol, 0.0f);
    AppendBox(d, {0.0f, 0.02f, 0.78f}, {0.05f, 0.05f, 0.22f}, beakCol, 0.0f);

    // Left & Right swept gull wings (partId = 7 & 8 for animated flapping!)
    AppendDoubleSidedQuad(d, {-0.12f, 0.02f,  0.24f}, {-0.12f, 0.02f, -0.22f}, {-1.65f, 0.18f, -0.35f}, {-1.50f, 0.18f, 0.08f}, wingCol, 7.0f);
    AppendDoubleSidedQuad(d, { 0.12f, 0.02f, -0.22f}, { 0.12f, 0.02f,  0.24f}, { 1.50f, 0.18f,  0.08f}, { 1.65f, 0.18f, -0.35f}, wingCol, 8.0f);
    return d;
}

MeshData ProceduralMesh::BuildLightBeamCylinderData() {
    MeshData d;
    AppendFrustumPrism(d, 16, {0.0f, 0.0f, 0.0f}, {0.0f, 110.0f, 0.0f}, 1.55f, 3.8f, glm::vec3(1.0f), 1.0f, false, false);
    return d;
}

MeshData ProceduralMesh::BuildPassagePortalData() {
    MeshData d;
    const glm::vec3 stoneDark(0.18f, 0.19f, 0.22f);
    const glm::vec3 stoneCarved(0.28f, 0.30f, 0.34f);
    const glm::vec3 runeGold(0.98f, 0.74f, 0.26f);

    // Circular terraced stone dais
    AppendFrustumPrism(d, 12, {0, -0.5f, 0}, {0, 0.9f, 0}, 8.8f, 7.6f, stoneDark);
    AppendFrustumPrism(d, 12, {0,  0.9f, 0}, {0, 1.6f, 0}, 6.8f, 6.2f, stoneCarved);

    // Twin monumental megalith arch pillars + carved lintel
    AppendBox(d, {-3.4f, 6.4f, 0.0f}, {1.05f, 5.2f, 1.15f}, stoneDark);
    AppendBox(d, { 3.4f, 6.4f, 0.0f}, {1.05f, 5.2f, 1.15f}, stoneDark);
    AppendBox(d, { 0.0f, 11.9f, 0.0f}, {4.9f, 0.95f, 1.35f}, stoneCarved);
    AppendOctaCrystal(d, {0.0f, 13.8f, 0.0f}, 0.85f, 1.35f, runeGold, 4.5f);
    return d;
}

MeshData ProceduralMesh::BuildNaturePodData(uint32_t kind) {
    MeshData d;
    const glm::vec3 barkCol(0.22f, 0.16f, 0.11f);
    const glm::vec3 podCol = (kind == 0u) ? glm::vec3(0.15f, 0.78f, 1.0f) : glm::vec3(1.0f, 0.32f, 0.08f);
    const glm::vec3 leafCol = (kind == 0u) ? glm::vec3(0.10f, 0.42f, 0.38f) : glm::vec3(0.38f, 0.16f, 0.09f);

    AppendFrustumPrism(d, 7, {0, -0.2f, 0}, {0, 3.8f, 0}, 0.48f, 0.26f, barkCol);
    for (int i = 0; i < 5; ++i) {
        float a = (static_cast<float>(i) / 5.0f) * kTwoPi;
        glm::vec3 dir(std::cos(a), 0.35f, std::sin(a));
        AppendBox(d, glm::vec3(0, 3.6f, 0) + dir * 1.4f, {0.95f, 0.22f, 0.48f}, leafCol, 0.0f, a);
    }
    AppendOctaCrystal(d, {0.0f, 4.5f, 0.0f}, 1.25f, 1.45f, podCol, 5.5f);
    return d;
}

MeshData ProceduralMesh::BuildHorizonRingData(float innerRadius, float outerRadius) {
    MeshData d;
    const glm::vec3 shoreCol(0.24f, 0.23f, 0.19f);
    const glm::vec3 slopeCol(0.10f, 0.16f, 0.11f);
    const glm::vec3 peakCol(0.16f, 0.16f, 0.18f);

    // Distant sculpted volcanic archipelago islands (10 organic multi-ring island domes)
    constexpr int kIslands = 10;
    constexpr int kAngSegs = 28;
    constexpr int kRadRings = 8;

    for (int isl = 0; isl < kIslands; ++isl) {
        float tRing = (isl % 2 == 0) ? 0.18f : 0.72f;
        float dist = innerRadius + (outerRadius - innerRadius) * tRing
                   + static_cast<float>((isl * 73) % 100) * 1.4f;
        float ang = (static_cast<float>(isl) / static_cast<float>(kIslands)) * kTwoPi + (isl % 2) * 0.21f;
        glm::vec2 center(std::cos(ang) * dist, std::sin(ang) * dist);

        float baseR = 240.0f + static_cast<float>((isl * 37) % 110);
        float maxH = 72.0f + static_cast<float>((isl * 53) % 75);
        bool hasCaldera = (isl % 3 == 0);

        std::vector<glm::vec3> ringPts((kRadRings + 1) * (kAngSegs + 1));
        std::vector<glm::vec3> ringCols((kRadRings + 1) * (kAngSegs + 1));

        for (int r = 0; r <= kRadRings; ++r) {
            float rf = static_cast<float>(r) / static_cast<float>(kRadRings);
            for (int a = 0; a <= kAngSegs; ++a) {
                float af = static_cast<float>(a) / static_cast<float>(kAngSegs);
                float theta = af * kTwoPi;
                float lobe = 1.0f + 0.22f * std::sin(theta * 3.0f + isl * 1.7f)
                                  + 0.12f * std::cos(theta * 5.0f - isl * 0.9f);
                float rad = rf * baseR * lobe;

                float profile = std::cos(rf * kPi * 0.5f);
                profile = std::max(profile, 0.0f);
                float h = -18.0f + (maxH + 18.0f) * std::pow(profile, 1.35f);
                h += std::sin(theta * 4.0f + rf * 5.0f + isl) * 6.5f * rf * (1.0f - rf);
                if (hasCaldera && rf < 0.28f) {
                    h -= (1.0f - rf / 0.28f) * maxH * 0.26f;
                }

                glm::vec3 wp(center.x + std::cos(theta) * rad, h, center.y + std::sin(theta) * rad);
                glm::vec3 col = shoreCol;
                if (h > maxH * 0.48f) col = peakCol;
                else if (h > 4.0f)    col = slopeCol;

                size_t idx = static_cast<size_t>(r) * (kAngSegs + 1) + a;
                ringPts[idx] = wp;
                ringCols[idx] = col;
            }
        }

        uint32_t baseV = static_cast<uint32_t>(d.vertices.size());
        for (int r = 0; r <= kRadRings; ++r) {
            for (int a = 0; a <= kAngSegs; ++a) {
                int r0 = std::max(r - 1, 0), r1 = std::min(r + 1, kRadRings);
                int a0 = (a == 0) ? (kAngSegs - 1) : (a - 1);
                int a1 = (a == kAngSegs) ? 1 : (a + 1);
                glm::vec3 dr = ringPts[r1 * (kAngSegs + 1) + a] - ringPts[r0 * (kAngSegs + 1) + a];
                glm::vec3 da = ringPts[r * (kAngSegs + 1) + a1] - ringPts[r * (kAngSegs + 1) + a0];
                glm::vec3 n = glm::cross(da, dr);
                if (glm::dot(n, n) < 1e-6f) n = glm::vec3(0.0f, 1.0f, 0.0f);
                else n = glm::normalize(n);
                if (n.y < 0.0f) n = -n;
                size_t idx = static_cast<size_t>(r) * (kAngSegs + 1) + a;
                d.vertices.push_back({ringPts[idx], n, glm::vec4(ringCols[idx], 0.0f)});
            }
        }
        int stride = kAngSegs + 1;
        for (int r = 0; r < kRadRings; ++r) {
            for (int a = 0; a < kAngSegs; ++a) {
                uint32_t i00 = baseV + static_cast<uint32_t>(r * stride + a);
                uint32_t i10 = i00 + 1u;
                uint32_t i01 = i00 + static_cast<uint32_t>(stride);
                uint32_t i11 = i01 + 1u;
                d.indices.push_back(i00); d.indices.push_back(i10); d.indices.push_back(i01);
                d.indices.push_back(i10); d.indices.push_back(i11); d.indices.push_back(i01);
            }
        }
    }
    return d;
}

MeshData ProceduralMesh::BuildVortexFunnelData() {
    MeshData d;
    // Unit funnel [y=0..1]: bottom radius 1.0 (ground ring), waist 0.24, top radius 0.48 (orb!)
    constexpr int kSegs = 24;
    constexpr int kRings = 12;
    for (int r = 0; r <= kRings; ++r) {
        float v = static_cast<float>(r) / static_cast<float>(kRings);
        float rad = (1.0f - v) * (1.0f - v) * 0.72f + 0.22f + v * 0.24f;
        for (int s = 0; s <= kSegs; ++s) {
            float u = static_cast<float>(s) / static_cast<float>(kSegs);
            float ang = u * kTwoPi;
            glm::vec3 n(std::cos(ang), 0.0f, std::sin(ang));
            glm::vec3 p(n.x * rad, v, n.z * rad);
            d.vertices.push_back({p, n, glm::vec4(u, v, 0.0f, 0.0f)});
        }
    }
    int stride = kSegs + 1;
    for (int r = 0; r < kRings; ++r) {
        for (int s = 0; s < kSegs; ++s) {
            uint32_t i00 = static_cast<uint32_t>(r * stride + s);
            uint32_t i10 = i00 + 1;
            uint32_t i01 = i00 + stride;
            uint32_t i11 = i01 + 1;
            d.indices.push_back(i00); d.indices.push_back(i10); d.indices.push_back(i01);
            d.indices.push_back(i10); d.indices.push_back(i11); d.indices.push_back(i01);
        }
    }
    return d;
}

MeshData ProceduralMesh::BuildSpiritRibbonData(const std::array<glm::vec3, 16>& pts, const glm::vec3& camPos, float baseHalfWidth) {
    MeshData d;
    const size_t n = pts.size();
    d.vertices.reserve(n * 2);
    d.indices.reserve((n - 1) * 6);
    for (size_t i = 0; i < n; ++i) {
        float v = static_cast<float>(i) / static_cast<float>(n - 1);
        glm::vec3 tang = (i + 1 < n) ? (pts[i + 1] - pts[i]) : (pts[i] - pts[i - 1]);
        if (glm::dot(tang, tang) < 1e-6f) tang = glm::vec3(0.0f, 0.0f, 1.0f);
        tang = glm::normalize(tang);
        glm::vec3 toCam = camPos - pts[i];
        if (glm::dot(toCam, toCam) < 1e-6f) toCam = glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 side = glm::cross(tang, glm::normalize(toCam));
        if (glm::dot(side, side) < 1e-6f) side = glm::vec3(1.0f, 0.0f, 0.0f);
        side = glm::normalize(side);
        float w = baseHalfWidth * (1.0f - v * 0.88f);
        d.vertices.push_back({pts[i] - side * w, glm::vec3(0, 1, 0), glm::vec4(0.0f, v, 0.0f, 0.0f)});
        d.vertices.push_back({pts[i] + side * w, glm::vec3(0, 1, 0), glm::vec4(1.0f, v, 0.0f, 0.0f)});
    }
    for (size_t i = 0; i + 1 < n; ++i) {
        uint32_t b = static_cast<uint32_t>(i * 2);
        d.indices.push_back(b + 0); d.indices.push_back(b + 1); d.indices.push_back(b + 2);
        d.indices.push_back(b + 1); d.indices.push_back(b + 3); d.indices.push_back(b + 2);
    }
    return d;
}

ProceduralMesh ProceduralMesh::CreatePassagePortal(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildPassagePortalData()); return m;
}
ProceduralMesh ProceduralMesh::CreateNaturePod(std::string_view label, uint32_t kind) {
    ProceduralMesh m; m.Upload(label, BuildNaturePodData(kind)); return m;
}
ProceduralMesh ProceduralMesh::CreateHorizonRing(std::string_view label, float innerRadius, float outerRadius) {
    ProceduralMesh m; m.Upload(label, BuildHorizonRingData(innerRadius, outerRadius)); return m;
}
ProceduralMesh ProceduralMesh::CreateVortexFunnel(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildVortexFunnelData()); return m;
}

MeshData ProceduralMesh::BuildOctaCoreData() {
    MeshData d;
    const glm::vec3 col(1.0f);
    // Central faceted double-pyramid diamond crystal (a=1.0 marks crisp geometric chassis)
    AppendOctaCrystal(d, {0.0f, 0.0f, 0.0f}, 0.88f, 1.32f, col, 1.0f);
    // 4 orbiting tactical stabilizer fins around the equator
    for (int i = 0; i < 4; ++i) {
        float a = static_cast<float>(i) * (kPi * 0.5f) + 0.3927f;
        glm::vec3 p(std::cos(a) * 1.18f, 0.0f, std::sin(a) * 1.18f);
        AppendOctaCrystal(d, p, 0.24f, 0.56f, col, 1.0f);
    }
    return d;
}

MeshData ProceduralMesh::BuildGyroRingCoreData() {
    MeshData d = BuildSphereData(0.56f, 16, 24, glm::vec3(1.0f), 0.35f);
    const glm::vec3 col(1.0f);
    // Smooth continuous connected 3D Torus rings tilted at 3 interlocking gimbal angles!
    auto appendTorusRing = [&](float majorR, float minorR, int majSegs, int minSegs, float tiltXRad, float tiltZRad) {
        const float cx = std::cos(tiltXRad), sx = std::sin(tiltXRad);
        const float cz = std::cos(tiltZRad), sz = std::sin(tiltZRad);
        auto rot = [&](const glm::vec3& v) {
            glm::vec3 vx(v.x, v.y * cx - v.z * sx, v.y * sx + v.z * cx);
            return glm::vec3(vx.x * cz - vx.y * sz, vx.x * sz + vx.y * cz, vx.z);
        };
        uint32_t baseV = static_cast<uint32_t>(d.vertices.size());
        for (int i = 0; i <= majSegs; ++i) {
            float u = (static_cast<float>(i) / static_cast<float>(majSegs)) * kTwoPi;
            float cu = std::cos(u), su = std::sin(u);
            for (int j = 0; j <= minSegs; ++j) {
                float v = (static_cast<float>(j) / static_cast<float>(minSegs)) * kTwoPi;
                float cv = std::cos(v), sv = std::sin(v);
                glm::vec3 lp((majorR + minorR * cv) * cu, minorR * sv, (majorR + minorR * cv) * su);
                glm::vec3 ln(cv * cu, sv, cv * su);
                d.vertices.push_back({rot(lp), glm::normalize(rot(ln)), glm::vec4(col, 1.0f)});
            }
        }
        int stride = minSegs + 1;
        for (int i = 0; i < majSegs; ++i) {
            for (int j = 0; j < minSegs; ++j) {
                uint32_t i00 = baseV + static_cast<uint32_t>(i * stride + j);
                uint32_t i10 = i00 + static_cast<uint32_t>(stride);
                uint32_t i01 = i00 + 1u;
                uint32_t i11 = i10 + 1u;
                d.indices.push_back(i00); d.indices.push_back(i10); d.indices.push_back(i01);
                d.indices.push_back(i10); d.indices.push_back(i11); d.indices.push_back(i01);
            }
        }
    };
    appendTorusRing(0.95f, 0.095f, 36, 10, 0.0f, 0.0f);
    appendTorusRing(1.16f, 0.075f, 36, 10, 1.05f, 0.25f);
    appendTorusRing(1.32f, 0.060f, 36, 10, -0.95f, -0.65f);
    return d;
}

MeshData ProceduralMesh::BuildStarPrismCoreData() {
    MeshData d;
    const glm::vec3 col(1.0f);
    // 3 intersecting elongated star-prism axes (Merkaba / Hyper-Prism silhouette)
    AppendOctaCrystal(d, {0.0f, 0.0f, 0.0f}, 0.58f, 1.48f, col, 1.0f);
    // Horizontal X and Z crystal blades
    for (int dir = 0; dir < 2; ++dir) {
        float yaw = dir * (kPi * 0.5f);
        AppendBox(d, {0.0f, 0.0f, 0.0f}, {1.38f, 0.28f, 0.28f}, col, 1.0f, yaw);
        AppendBox(d, {0.0f, 0.0f, 0.0f}, {0.98f, 0.42f, 0.42f}, col, 1.0f, yaw + 0.7854f);
    }
    // Crown & nadir floating energy chevrons
    AppendOctaCrystal(d, {0.0f,  1.25f, 0.0f}, 0.34f, 0.36f, col, 1.0f);
    AppendOctaCrystal(d, {0.0f, -1.25f, 0.0f}, 0.34f, 0.36f, col, 1.0f);
    return d;
}

bool ProceduralMesh::LoadObjData(
    const std::filesystem::path& filename,
    MeshData& out,
    const glm::vec3& tint,
    float colorDataA) {
    std::error_code ec;
    const std::filesystem::path candidates[4] = {
        filename,
        std::filesystem::path("data/models") / filename,
        std::filesystem::path("../data/models") / filename,
        std::filesystem::path("../../data/models") / filename
    };
    std::filesystem::path resolved;
    for (const auto& c : candidates) {
        if (std::filesystem::exists(c, ec) && std::filesystem::is_regular_file(c, ec)) {
            resolved = c;
            break;
        }
    }
    if (resolved.empty()) return false;

    std::ifstream ifs(resolved);
    if (!ifs.is_open()) return false;

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs;
    positions.reserve(1024);
    normals.reserve(1024);

    out.vertices.clear();
    out.indices.clear();

    auto parseFaceIdx = [](const std::string& tok, int& vi, int& ti, int& ni) {
        vi = ti = ni = 0;
        size_t s1 = tok.find('/');
        if (s1 == std::string::npos) {
            vi = std::stoi(tok);
            return;
        }
        vi = std::stoi(tok.substr(0, s1));
        size_t s2 = tok.find('/', s1 + 1);
        if (s2 == std::string::npos) {
            if (s1 + 1 < tok.size()) ti = std::stoi(tok.substr(s1 + 1));
            return;
        }
        if (s2 > s1 + 1) ti = std::stoi(tok.substr(s1 + 1, s2 - s1 - 1));
        if (s2 + 1 < tok.size()) ni = std::stoi(tok.substr(s2 + 1));
    };

    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") {
            glm::vec3 p(0.0f);
            if (ss >> p.x >> p.y >> p.z) positions.push_back(p);
        } else if (tag == "vn") {
            glm::vec3 n(0.0f, 1.0f, 0.0f);
            if (ss >> n.x >> n.y >> n.z) {
                float len = glm::length(n);
                normals.push_back(len > 1e-5f ? (n / len) : glm::vec3(0.0f, 1.0f, 0.0f));
            }
        } else if (tag == "vt") {
            glm::vec2 uv(0.0f);
            if (ss >> uv.x >> uv.y) uvs.push_back(uv);
        } else if (tag == "f") {
            std::vector<MeshVertex> poly;
            std::string tok;
            while (ss >> tok) {
                int vi = 0, ti = 0, ni = 0;
                try {
                    parseFaceIdx(tok, vi, ti, ni);
                } catch (...) {
                    continue;
                }
                if (vi < 0) vi = static_cast<int>(positions.size()) + 1 + vi;
                if (ni < 0) ni = static_cast<int>(normals.size()) + 1 + ni;
                if (vi < 1 || vi > static_cast<int>(positions.size())) continue;
                MeshVertex mv{};
                mv.position = positions[static_cast<size_t>(vi - 1)];
                mv.normal = (ni >= 1 && ni <= static_cast<int>(normals.size()))
                    ? normals[static_cast<size_t>(ni - 1)]
                    : glm::vec3(0.0f, 1.0f, 0.0f);
                mv.colorData = glm::vec4(tint, colorDataA);
                poly.push_back(mv);
            }
            if (poly.size() >= 3) {
                // Compute flat face normal if OBJ omitted normals
                if (normals.empty()) {
                    glm::vec3 fn = glm::cross(poly[1].position - poly[0].position, poly[2].position - poly[0].position);
                    float fl = glm::length(fn);
                    fn = (fl > 1e-5f) ? (fn / fl) : glm::vec3(0.0f, 1.0f, 0.0f);
                    for (auto& mv : poly) mv.normal = fn;
                }
                for (size_t k = 1; k + 1 < poly.size(); ++k) {
                    uint32_t base = static_cast<uint32_t>(out.vertices.size());
                    out.vertices.push_back(poly[0]);
                    out.vertices.push_back(poly[k]);
                    out.vertices.push_back(poly[k + 1]);
                    out.indices.push_back(base);
                    out.indices.push_back(base + 1u);
                    out.indices.push_back(base + 2u);
                }
            }
        }
    }
    return !out.vertices.empty() && !out.indices.empty();
}

ProceduralMesh ProceduralMesh::CreateOctaCore(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildOctaCoreData()); return m;
}
ProceduralMesh ProceduralMesh::CreateGyroRingCore(std::string_view label) {
    ProceduralMesh m;
    MeshData objData;
    if (LoadObjData("kai0_geocore.obj", objData, glm::vec3(1.0f), 1.0f)) {
        m.Upload(label, objData);
    } else {
        m.Upload(label, BuildGyroRingCoreData());
    }
    return m;
}
ProceduralMesh ProceduralMesh::CreateStarPrismCore(std::string_view label) {
    ProceduralMesh m; m.Upload(label, BuildStarPrismCoreData()); return m;
}

} // namespace primordia::render
