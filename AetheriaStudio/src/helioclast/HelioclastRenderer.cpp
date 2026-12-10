#include "helioclast/HelioclastRenderer.hpp"

#include "core/Log.hpp"
#include "rhi/Bindings.hpp"
#include "rhi/GpuTypes.hpp"

#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace primordia::helioclast {

namespace {

constexpr float kPi = 3.14159265f;

struct BeamVertex {
    glm::vec3 pos;
    glm::vec4 colorPower;
    glm::vec2 uv;
};

struct ParticleVertex {
    glm::vec3 pos;
    glm::vec4 colorSize;
    glm::vec2 uv;
};

struct alignas(16) HelioBeamGpu {
    glm::vec4 startEndXZ;
    glm::vec4 colorPower;
};

struct alignas(16) HelioReactionGpu {
    glm::vec4 posKindPower;
};

struct alignas(16) HelioBeamsSsboData {
    uint32_t beamCount = 0;
    uint32_t reactCount = 0;
    uint32_t pad0 = 0;
    uint32_t pad1 = 0;
    std::array<HelioBeamGpu, 96> beams{};
    std::array<HelioReactionGpu, 24> reactions{};
};

// Procedural Mesh Composition Helpers
void AppendBox(render::MeshData& md, glm::vec3 center, glm::vec3 size, glm::vec3 rotEuler = {0, 0, 0}) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    if (std::abs(rotEuler.y) > 1e-4f) m = glm::rotate(m, rotEuler.y, glm::vec3(0, 1, 0));
    if (std::abs(rotEuler.x) > 1e-4f) m = glm::rotate(m, rotEuler.x, glm::vec3(1, 0, 0));
    if (std::abs(rotEuler.z) > 1e-4f) m = glm::rotate(m, rotEuler.z, glm::vec3(0, 0, 1));
    m = glm::scale(m, size);
    glm::mat3 nm = glm::mat3(glm::transpose(glm::inverse(m)));

    const glm::vec3 n[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    const glm::vec3 u[6] = {{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
    const glm::vec3 v[6] = {{0,1,0},{0,1,0},{0,0,-1},{0,0,1},{0,1,0},{0,1,0}};
    for (int f = 0; f < 6; ++f) {
        uint32_t s = static_cast<uint32_t>(md.vertices.size());
        glm::vec3 c = n[f] * 0.5f;
        glm::vec3 wn = glm::normalize(nm * n[f]);
        auto pushV = [&](glm::vec3 lp, glm::vec2 uv) {
            glm::vec3 wp = glm::vec3(m * glm::vec4(lp, 1.0f));
            md.vertices.push_back({wp, wn, {uv.x, uv.y, 0.0f, 0.0f}});
        };
        pushV(c - u[f] * 0.5f - v[f] * 0.5f, {0, 0});
        pushV(c + u[f] * 0.5f - v[f] * 0.5f, {1, 0});
        pushV(c + u[f] * 0.5f + v[f] * 0.5f, {1, 1});
        pushV(c - u[f] * 0.5f + v[f] * 0.5f, {0, 1});
        md.indices.insert(md.indices.end(), {s, s + 1, s + 2, s, s + 2, s + 3});
    }
}

void AppendCylinder(render::MeshData& md, glm::vec3 basePos, float rBot, float rTop, float height, int segs) {
    uint32_t baseIdx = static_cast<uint32_t>(md.vertices.size());
    for (int i = 0; i <= segs; ++i) {
        float a = static_cast<float>(i) / static_cast<float>(segs) * 2.0f * kPi;
        float c = std::cos(a), s = std::sin(a);
        glm::vec3 n = glm::normalize(glm::vec3(c, (rBot - rTop) / std::max(height, 0.1f), s));
        md.vertices.push_back({basePos + glm::vec3(c * rBot, 0.0f, s * rBot), n, {static_cast<float>(i) / segs, 0.0f, 0.0f, 0.0f}});
        md.vertices.push_back({basePos + glm::vec3(c * rTop, height, s * rTop), n, {static_cast<float>(i) / segs, 1.0f, 0.0f, 0.0f}});
    }
    for (int i = 0; i < segs; ++i) {
        uint32_t b = baseIdx + static_cast<uint32_t>(i) * 2;
        md.indices.insert(md.indices.end(), {b, b + 2, b + 1, b + 1, b + 2, b + 3});
    }
    // Top cap
    if (rTop > 0.01f) {
        uint32_t tc = static_cast<uint32_t>(md.vertices.size());
        md.vertices.push_back({basePos + glm::vec3(0.0f, height, 0.0f), {0, 1, 0}, {0.5f, 0.5f, 0, 0}});
        for (int i = 0; i <= segs; ++i) {
            float a = static_cast<float>(i) / static_cast<float>(segs) * 2.0f * kPi;
            md.vertices.push_back({basePos + glm::vec3(std::cos(a) * rTop, height, std::sin(a) * rTop), {0, 1, 0}, {0, 0, 0, 0}});
        }
        for (int i = 0; i < segs; ++i) {
            md.indices.insert(md.indices.end(), {tc, tc + 1 + static_cast<uint32_t>(i), tc + 1 + static_cast<uint32_t>(i + 1)});
        }
    }
}

void AppendOctaCrystal(render::MeshData& md, glm::vec3 center, float radius, float height) {
    glm::vec3 top = center + glm::vec3(0, height * 0.5f, 0);
    glm::vec3 bot = center - glm::vec3(0, height * 0.5f, 0);
    glm::vec3 eq[4] = {
        center + glm::vec3(radius, 0, 0),
        center + glm::vec3(0, 0, radius),
        center + glm::vec3(-radius, 0, 0),
        center + glm::vec3(0, 0, -radius)
    };
    auto addTri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
        glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        uint32_t s = static_cast<uint32_t>(md.vertices.size());
        md.vertices.push_back({a, n, {0, 0, 0, 0}});
        md.vertices.push_back({b, n, {1, 0, 0, 0}});
        md.vertices.push_back({c, n, {0.5f, 1, 0, 0}});
        md.indices.insert(md.indices.end(), {s, s + 1, s + 2});
    };
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        addTri(top, eq[j], eq[i]);
        addTri(bot, eq[i], eq[j]);
    }
}

void AppendTorusRing(render::MeshData& md, glm::vec3 center, float rIn, float rOut, float halfH, int segs, glm::vec3 rotEuler = {0, 0, 0}) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    if (std::abs(rotEuler.x) > 1e-4f) m = glm::rotate(m, rotEuler.x, glm::vec3(1, 0, 0));
    if (std::abs(rotEuler.y) > 1e-4f) m = glm::rotate(m, rotEuler.y, glm::vec3(0, 1, 0));
    if (std::abs(rotEuler.z) > 1e-4f) m = glm::rotate(m, rotEuler.z, glm::vec3(0, 0, 1));
    glm::mat3 nm = glm::mat3(m);

    uint32_t start = static_cast<uint32_t>(md.vertices.size());
    for (int i = 0; i <= segs; ++i) {
        float a = static_cast<float>(i) / static_cast<float>(segs) * 2.0f * kPi;
        float c = std::cos(a), s = std::sin(a);
        auto push = [&](glm::vec3 p, glm::vec3 n) {
            md.vertices.push_back({glm::vec3(m * glm::vec4(p, 1.0f)), glm::normalize(nm * n), {0, 0, 0, 0}});
        };
        push({c * rIn,  halfH, s * rIn},  {0, 1, 0});
        push({c * rOut, halfH, s * rOut}, {0, 1, 0});
        push({c * rOut, -halfH, s * rOut}, {c, 0, s});
        push({c * rIn,  -halfH, s * rIn},  {-c, 0, -s});
    }
    for (int i = 0; i < segs; ++i) {
        uint32_t b = start + static_cast<uint32_t>(i) * 4;
        uint32_t n = b + 4;
        md.indices.insert(md.indices.end(), {b, n, b + 1, b + 1, n, n + 1});
        md.indices.insert(md.indices.end(), {b + 1, n + 1, b + 2, b + 2, n + 1, n + 2});
        md.indices.insert(md.indices.end(), {b + 3, b + 2, n + 3, b + 2, n + 2, n + 3});
    }
}

render::MeshData MakeDiscMesh(float radius, int segs, float yTop, float thickness) {
    render::MeshData md;
    uint32_t topCenter = static_cast<uint32_t>(md.vertices.size());
    md.vertices.push_back({{0.0f, yTop, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.5f, 0.5f, 0.0f, 0.0f}});
    for (int i = 0; i <= segs; ++i) {
        float a = static_cast<float>(i) / static_cast<float>(segs) * 2.0f * kPi;
        float c = std::cos(a), s = std::sin(a);
        md.vertices.push_back({{c * radius, yTop, s * radius}, {0.0f, 1.0f, 0.0f}, {0.5f + 0.5f * c, 0.5f + 0.5f * s, 0.0f, 0.0f}});
    }
    for (int i = 0; i < segs; ++i) {
        md.indices.push_back(topCenter);
        md.indices.push_back(topCenter + 1 + static_cast<uint32_t>(i));
        md.indices.push_back(topCenter + 1 + static_cast<uint32_t>(i + 1));
    }
    uint32_t rimStart = static_cast<uint32_t>(md.vertices.size());
    for (int i = 0; i <= segs; ++i) {
        float a = static_cast<float>(i) / static_cast<float>(segs) * 2.0f * kPi;
        float c = std::cos(a), s = std::sin(a);
        glm::vec3 n(c, 0.0f, s);
        md.vertices.push_back({{c * radius, yTop, s * radius}, n, {static_cast<float>(i) / segs, 1.0f, 0.0f, 0.0f}});
        md.vertices.push_back({{c * radius, yTop - thickness, s * radius}, n, {static_cast<float>(i) / segs, 0.0f, 0.0f, 0.0f}});
    }
    for (int i = 0; i < segs; ++i) {
        uint32_t b = rimStart + static_cast<uint32_t>(i) * 2;
        md.indices.insert(md.indices.end(), {b, b + 2, b + 1, b + 1, b + 2, b + 3});
    }
    return md;
}

render::MeshData MakeRingMesh(float rIn, float rOut, int segs, float halfH) {
    render::MeshData md;
    AppendTorusRing(md, {0, 0, 0}, rIn, rOut, halfH, segs);
    return md;
}

render::MeshData MakePrismMesh() {
    render::MeshData md;
    glm::vec3 p[3] = {{0.0f, 0.0f, 1.0f}, {0.866f, 0.0f, -0.5f}, {-0.866f, 0.0f, -0.5f}};
    auto addTri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 n) {
        uint32_t s = static_cast<uint32_t>(md.vertices.size());
        md.vertices.push_back({a, n, {0.0f, 0.0f, 0.0f, 0.0f}});
        md.vertices.push_back({b, n, {1.0f, 0.0f, 0.0f, 0.0f}});
        md.vertices.push_back({c, n, {0.5f, 1.0f, 0.0f, 0.0f}});
        md.indices.insert(md.indices.end(), {s, s + 1, s + 2});
    };
    addTri(p[0] + glm::vec3(0, 1.8f, 0), p[1] + glm::vec3(0, 1.8f, 0), p[2] + glm::vec3(0, 1.8f, 0), {0, 1, 0});
    for (int i = 0; i < 3; ++i) {
        glm::vec3 a = p[i];
        glm::vec3 b = p[(i + 1) % 3];
        glm::vec3 n = glm::normalize(glm::cross(b - a, glm::vec3(0, 1, 0)));
        addTri(a, b, b + glm::vec3(0, 1.8f, 0), n);
        addTri(a, b + glm::vec3(0, 1.8f, 0), a + glm::vec3(0, 1.8f, 0), n);
    }
    return md;
}

render::MeshData MakeBoxMesh() {
    render::MeshData md;
    AppendBox(md, {0, 0, 0}, {1, 1, 1});
    return md;
}

render::MeshData MakeSphereMesh(int stacks = 14, int slices = 24) {
    render::MeshData md;
    for (int i = 0; i <= stacks; ++i) {
        float v = static_cast<float>(i) / static_cast<float>(stacks);
        float phi = v * kPi;
        for (int j = 0; j <= slices; ++j) {
            float u = static_cast<float>(j) / static_cast<float>(slices);
            float theta = u * 2.0f * kPi;
            glm::vec3 p(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            md.vertices.push_back({p, p, {u, v, 0.0f, 0.0f}});
        }
    }
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            uint32_t a = static_cast<uint32_t>(i * (slices + 1) + j);
            uint32_t b = a + static_cast<uint32_t>(slices + 1);
            md.indices.insert(md.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    return md;
}

// --- MULTI-PART ENVIRONMENT & CONSTRUCT MESHES ---
render::MeshData MakePedestalMesh() {
    render::MeshData md;
    AppendCylinder(md, {0, 0.0f, 0}, 2.15f, 1.85f, 0.45f, 8);
    AppendCylinder(md, {0, 0.45f, 0}, 1.55f, 1.35f, 0.40f, 8);
    return md;
}

render::MeshData MakeObeliskMesh() {
    render::MeshData md;
    AppendCylinder(md, {0, 0.0f, 0}, 2.6f, 2.0f, 1.4f, 8);
    AppendCylinder(md, {0, 1.4f, 0}, 1.65f, 0.80f, 8.0f, 4);
    AppendBox(md, {0.0f, 9.6f, 0.0f}, {2.0f, 0.38f, 2.0f});
    return md;
}

render::MeshData MakeObeliskLanternMesh() {
    render::MeshData md;
    AppendOctaCrystal(md, {0, 11.4f, 0}, 1.35f, 3.2f);
    return md;
}

render::MeshData MakePortalArchMesh() {
    render::MeshData md;
    AppendBox(md, {-2.6f, 2.2f, 0.0f}, {0.9f, 4.4f, 1.2f});
    AppendBox(md, { 2.6f, 2.2f, 0.0f}, {0.9f, 4.4f, 1.2f});
    AppendBox(md, { 0.0f, 4.6f, 0.0f}, {6.4f, 0.9f, 1.4f});
    AppendTorusRing(md, {0.0f, 2.4f, 0.0f}, 1.75f, 2.15f, 0.25f, 20, {kPi * 0.5f, 0, 0});
    return md;
}

render::MeshData MakeChevronMesh() {
    render::MeshData md;
    AppendBox(md, {-0.65f, 0.0f, 0.0f}, {0.35f, 0.12f, 1.45f}, {0, 0.55f, 0});
    AppendBox(md, { 0.65f, 0.0f, 0.0f}, {0.35f, 0.12f, 1.45f}, {0, -0.55f, 0});
    return md;
}

render::MeshData MakeEmitterTurretMesh() {
    render::MeshData md;
    AppendCylinder(md, {0, 0.0f, 0}, 2.2f, 1.8f, 1.0f, 8);
    AppendBox(md, {0.0f, 1.6f, 0.2f}, {1.6f, 1.3f, 2.6f});
    AppendBox(md, {-1.05f, 1.6f, -0.3f}, {0.35f, 1.0f, 1.8f});
    AppendBox(md, { 1.05f, 1.6f, -0.3f}, {0.35f, 1.0f, 1.8f});
    AppendTorusRing(md, {0.0f, 1.6f, 1.65f}, 0.55f, 0.95f, 0.22f, 16, {kPi * 0.5f, 0, 0});
    return md;
}

render::MeshData MakeMirrorHeadMesh() {
    render::MeshData md;
    // Brushed-gold U-yoke gimbal frame + aiming collimator fin
    AppendBox(md, {-1.65f, 1.30f, 0.0f}, {0.36f, 2.35f, 0.50f});
    AppendBox(md, { 1.65f, 1.30f, 0.0f}, {0.36f, 2.35f, 0.50f});
    AppendBox(md, { 0.0f,  0.22f, 0.0f}, {3.55f, 0.34f, 0.56f});
    AppendBox(md, { 0.0f,  2.75f, 0.0f}, {3.25f, 0.26f, 0.44f});
    AppendBox(md, { 0.0f,  1.50f, 0.65f}, {0.26f, 0.26f, 1.25f});
    return md;
}

render::MeshData MakeMirrorGlassMesh() {
    render::MeshData md;
    // High-gloss reflective silver-cyan mirror dish
    AppendBox(md, {0.0f, 1.50f, 0.0f}, {2.90f, 2.35f, 0.22f});
    return md;
}

render::MeshData MakePrismHeadMesh() {
    render::MeshData md;
    // Ornate 3-claw brass chalice cradle
    for (int k = 0; k < 3; ++k) {
        float a = static_cast<float>(k) * (2.0f * kPi / 3.0f);
        AppendBox(md, {std::cos(a) * 1.15f, 0.78f, std::sin(a) * 1.15f}, {0.30f, 1.55f, 0.30f}, {0, -a, 0.28f});
    }
    AppendTorusRing(md, {0.0f, 1.55f, 0.0f}, 1.05f, 1.38f, 0.16f, 18);
    return md;
}

render::MeshData MakePrismCrystalMesh() {
    render::MeshData md;
    // Faceted iridescent dispersion diamond
    AppendOctaCrystal(md, {0.0f, 2.25f, 0.0f}, 1.50f, 3.05f);
    return md;
}

render::MeshData MakeCondenserHeadMesh() {
    render::MeshData md;
    // Heavy bronze railgun chassis + twin side rails
    AppendBox(md, {0.0f, 1.05f, 0.0f}, {2.0f, 0.52f, 2.65f});
    AppendBox(md, {-1.15f, 1.55f, 0.1f}, {0.32f, 0.55f, 2.55f});
    AppendBox(md, { 1.15f, 1.55f, 0.1f}, {0.32f, 0.55f, 2.55f});
    return md;
}

render::MeshData MakeCondenserLensMesh() {
    render::MeshData md;
    // 3 stepped concentric focusing lens rings
    AppendTorusRing(md, {0.0f, 1.65f, -0.65f}, 1.05f, 1.50f, 0.22f, 20, {kPi * 0.5f, 0, 0});
    AppendTorusRing(md, {0.0f, 1.65f,  0.25f}, 0.75f, 1.15f, 0.20f, 18, {kPi * 0.5f, 0, 0});
    AppendTorusRing(md, {0.0f, 1.65f,  1.10f}, 0.44f, 0.78f, 0.18f, 16, {kPi * 0.5f, 0, 0});
    return md;
}

render::MeshData MakeCollectorHeadMesh() {
    render::MeshData md;
    // Sculpted bronze dynamo spire
    AppendCylinder(md, {0.0f, 0.0f, 0.0f}, 0.68f, 0.42f, 2.6f, 8);
    AppendTorusRing(md, {0.0f, 1.65f, 0.0f}, 0.75f, 1.05f, 0.14f, 16);
    return md;
}

render::MeshData MakeCollectorWingsMesh() {
    render::MeshData md;
    // Twin angled photovoltaic solar wings + upper crystal
    AppendBox(md, {-1.75f, 1.45f, 0.0f}, {2.35f, 0.14f, 1.65f}, {0.35f, 0.0f,  0.24f});
    AppendBox(md, { 1.75f, 1.45f, 0.0f}, {2.35f, 0.14f, 1.65f}, {0.35f, 0.0f, -0.24f});
    AppendOctaCrystal(md, {0.0f, 3.05f, 0.0f}, 0.62f, 1.15f);
    return md;
}

render::MeshData MakeAmpHeadMesh() {
    render::MeshData md;
    // Heavy bronze tuning-fork base
    AppendBox(md, {0.0f, 0.42f, 0.0f}, {2.45f, 0.52f, 1.35f});
    AppendBox(md, {-1.15f, 0.95f, 0.0f}, {0.36f, 0.85f, 0.75f});
    AppendBox(md, { 1.15f, 0.95f, 0.0f}, {0.36f, 0.85f, 0.75f});
    return md;
}

render::MeshData MakeAmpBladesMesh() {
    render::MeshData md;
    // Triple-bladed glowing emerald diffraction prongs
    AppendBox(md, {-0.92f, 1.85f, 0.0f}, {0.36f, 2.55f, 0.56f}, {0, 0,  0.12f});
    AppendBox(md, { 0.00f, 2.05f, 0.0f}, {0.42f, 2.95f, 0.66f});
    AppendBox(md, { 0.92f, 1.85f, 0.0f}, {0.36f, 2.55f, 0.56f}, {0, 0, -0.12f});
    return md;
}

render::MeshData MakeEnemyCoreMesh() {
    render::MeshData md;
    AppendOctaCrystal(md, {0, 0, 0}, 0.52f, 0.95f);
    return md;
}

render::MeshData MakeEnemyWingMesh() {
    render::MeshData md;
    AppendBox(md, {0, 0, 0}, {0.26f, 0.95f, 0.75f});
    return md;
}

// --- DISTINCT MULTI-PART ENEMY MESHES ---
render::MeshData MakeShardEnemyMesh() {
    render::MeshData md;
    // Swept-wing angular starfighter hull
    AppendBox(md, {0, 0.0f, 0.15f}, {0.55f, 0.45f, 2.1f});
    AppendBox(md, {-0.75f, -0.05f, -0.35f}, {1.2f, 0.16f, 0.95f}, {0, 0.45f, 0});
    AppendBox(md, { 0.75f, -0.05f, -0.35f}, {1.2f, 0.16f, 0.95f}, {0, -0.45f, 0});
    AppendOctaCrystal(md, {0, 0.35f, 0.1f}, 0.42f, 0.75f);
    return md;
}

render::MeshData MakeHulkEnemyMesh() {
    render::MeshData md;
    // Broad-shouldered armored golem with heavy pauldrons
    AppendBox(md, {0, 0.1f, 0}, {1.35f, 1.35f, 1.05f});
    AppendBox(md, {-0.95f, 0.45f, 0}, {0.65f, 0.85f, 0.95f});
    AppendBox(md, { 0.95f, 0.45f, 0}, {0.65f, 0.85f, 0.95f});
    AppendBox(md, {0, 0.95f, 0.15f}, {0.65f, 0.55f, 0.65f});
    AppendOctaCrystal(md, {0, 0.25f, 0.62f}, 0.38f, 0.65f);
    return md;
}

render::MeshData MakeWraithEnemyMesh() {
    render::MeshData md;
    // Floating crystal sentinel + tilted energy shield ring
    AppendOctaCrystal(md, {0, 0.35f, 0}, 0.72f, 1.95f);
    AppendTorusRing(md, {0, 0.35f, 0}, 0.95f, 1.22f, 0.12f, 20, {0.35f, 0, 0.25f});
    return md;
}

render::MeshData MakeHydraEnemyMesh() {
    render::MeshData md;
    // Tri-core orbiting crystal triad
    for (int k = 0; k < 3; ++k) {
        float a = static_cast<float>(k) * (2.0f * kPi / 3.0f);
        AppendOctaCrystal(md, {std::cos(a) * 0.75f, 0.2f, std::sin(a) * 0.75f}, 0.48f, 1.25f);
    }
    AppendTorusRing(md, {0, 0.0f, 0}, 0.55f, 0.88f, 0.10f, 16);
    return md;
}

render::MeshData MakeStalkerEnemyMesh() {
    render::MeshData md;
    // Twin-tailed dark-void interceptor
    AppendBox(md, {0, 0.15f, 0.3f}, {0.50f, 0.35f, 1.85f});
    AppendBox(md, {-0.65f, 0.35f, -0.65f}, {0.22f, 0.75f, 1.15f}, {0.25f, 0, -0.2f});
    AppendBox(md, { 0.65f, 0.35f, -0.65f}, {0.22f, 0.75f, 1.15f}, {0.25f, 0,  0.2f});
    return md;
}

render::MeshData MakeSprinterEnemyMesh() {
    render::MeshData md;
    // Razor-slim needle dart
    AppendBox(md, {0, 0.1f, 0.1f}, {0.34f, 0.28f, 2.3f});
    AppendBox(md, {0, 0.25f, -0.55f}, {1.45f, 0.10f, 0.55f});
    return md;
}

render::MeshData MakeBossBodyMesh() {
    render::MeshData md;
    // Colossal tiered titan core + 3 floating crown spires + armor skirt
    AppendCylinder(md, {0, -0.85f, 0}, 1.15f, 0.75f, 1.75f, 8);
    AppendOctaCrystal(md, {0, 0.25f, 0}, 1.05f, 2.2f);
    for (int k = 0; k < 3; ++k) {
        float a = static_cast<float>(k) * (2.0f * kPi / 3.0f);
        AppendOctaCrystal(md, {std::cos(a) * 1.1f, 1.15f, std::sin(a) * 1.1f}, 0.32f, 1.1f);
    }
    return md;
}

} // namespace

bool HelioclastRenderer::Initialize(rhi::ShaderManager& shaders, int width, int height) {
    bool ok = true;
    ok &= shaders.RegisterGraphics("helio_sky",         "helioclast/sky_nebula.vert",      "helioclast/sky_nebula.frag");
    ok &= shaders.RegisterGraphics("helio_foundry",     "helioclast/foundry_pbr.vert",     "helioclast/foundry_pbr.frag");
    ok &= shaders.RegisterGraphics("helio_beam",        "helioclast/laser_beam.vert",      "helioclast/laser_beam.frag");
    ok &= shaders.RegisterGraphics("helio_singularity", "helioclast/singularity.vert",     "helioclast/singularity.frag");
    ok &= shaders.RegisterGraphics("helio_particles",   "helioclast/helio_particles.vert", "helioclast/helio_particles.frag");
    ok &= shaders.RegisterGraphics("helio_tonemap",     "render/fullscreen.vert",          "helioclast/helio_tonemap.frag");
    if (!ok) {
        Logger::Instance().Error("HelioclastRenderer shader registration failed");
        return false;
    }

    uboCamera_.Create("UBO_Helio_Camera");
    uboCamera_.Storage(sizeof(rhi::CameraUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);
    uboLighting_.Create("UBO_Helio_Lighting");
    uboLighting_.Storage(sizeof(rhi::LightingUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);
    uboObject_.Create("UBO_Helio_Object");
    uboObject_.Storage(sizeof(rhi::ObjectUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);
    uboPostFx_.Create("UBO_Helio_PostFx");
    uboPostFx_.Storage(sizeof(rhi::PostFxUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);

    ssboBeams_.Create("SSBO_Helio_Beams");
    ssboBeams_.Storage(sizeof(HelioBeamsSsboData), nullptr, GL_DYNAMIC_STORAGE_BIT);

    fullscreenVao_.Create("VAO_Helio_Fullscreen");

    beamVbo_.Create("VBO_Helio_Beams");
    beamVbo_.Storage(6144 * sizeof(BeamVertex), nullptr, GL_DYNAMIC_STORAGE_BIT);
    beamVao_.Create("VAO_Helio_Beams");
    glVertexArrayVertexBuffer(beamVao_.Id(), 0, beamVbo_.Id(), 0, sizeof(BeamVertex));
    for (GLuint a = 0; a < 3; ++a) {
        glEnableVertexArrayAttrib(beamVao_.Id(), a);
        glVertexArrayAttribBinding(beamVao_.Id(), a, 0);
    }
    glVertexArrayAttribFormat(beamVao_.Id(), 0, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(BeamVertex, pos)));
    glVertexArrayAttribFormat(beamVao_.Id(), 1, 4, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(BeamVertex, colorPower)));
    glVertexArrayAttribFormat(beamVao_.Id(), 2, 2, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(BeamVertex, uv)));

    particleVbo_.Create("VBO_Helio_Particles");
    particleVbo_.Storage(24000 * sizeof(ParticleVertex), nullptr, GL_DYNAMIC_STORAGE_BIT);
    particleVao_.Create("VAO_Helio_Particles");
    glVertexArrayVertexBuffer(particleVao_.Id(), 0, particleVbo_.Id(), 0, sizeof(ParticleVertex));
    for (GLuint a = 0; a < 3; ++a) {
        glEnableVertexArrayAttrib(particleVao_.Id(), a);
        glVertexArrayAttribBinding(particleVao_.Id(), a, 0);
    }
    glVertexArrayAttribFormat(particleVao_.Id(), 0, 3, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(ParticleVertex, pos)));
    glVertexArrayAttribFormat(particleVao_.Id(), 1, 4, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(ParticleVertex, colorSize)));
    glVertexArrayAttribFormat(particleVao_.Id(), 2, 2, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offsetof(ParticleVertex, uv)));

    BuildProceduralMeshes();
    AllocateTargets(width, height);
    initialized_ = true;
    return true;
}

void HelioclastRenderer::Shutdown() {
    deckMesh_.Reset();
    ringMesh_.Reset();
    boxMesh_.Reset();
    prismMesh_.Reset();
    sphereMesh_.Reset();
    pedestalMesh_.Reset();
    obeliskMesh_.Reset();
    obeliskLanternMesh_.Reset();
    portalArchMesh_.Reset();
    chevronMesh_.Reset();
    collarMesh_.Reset();
    groundHaloMesh_.Reset();
    roadNodeMesh_.Reset();
    roadBollardMesh_.Reset();
    emitterTurretMesh_.Reset();
    mirrorHeadMesh_.Reset();
    mirrorGlassMesh_.Reset();
    prismHeadMesh_.Reset();
    prismCrystalMesh_.Reset();
    condenserHeadMesh_.Reset();
    condenserLensMesh_.Reset();
    collectorHeadMesh_.Reset();
    collectorWingsMesh_.Reset();
    ampHeadMesh_.Reset();
    ampBladesMesh_.Reset();
    shardMesh_.Reset();
    hulkMesh_.Reset();
    wraithMesh_.Reset();
    hydraMesh_.Reset();
    stalkerMesh_.Reset();
    sprinterMesh_.Reset();
    bossBodyMesh_.Reset();
    enemyCoreMesh_.Reset();
    enemyWingMesh_.Reset();

    hdrFbo_.Reset();
    hdrColor_.Reset();
    depthTex_.Reset();
    ldrFbo_.Reset();
    ldrColor_.Reset();
    uboCamera_.Reset();
    uboLighting_.Reset();
    uboObject_.Reset();
    uboPostFx_.Reset();
    ssboBeams_.Reset();
    fullscreenVao_.Reset();
    beamVao_.Reset();
    beamVbo_.Reset();
    particleVao_.Reset();
    particleVbo_.Reset();
    particles_.clear();
    initialized_ = false;
}

void HelioclastRenderer::Resize(int width, int height) {
    if (!initialized_) return;
    width = std::max(width, 64);
    height = std::max(height, 64);
    if (width == width_ && height == height_) return;
    AllocateTargets(width, height);
}

void HelioclastRenderer::AllocateTargets(int width, int height) {
    width_ = std::max(width, 64);
    height_ = std::max(height, 64);

    hdrColor_.Create(GL_TEXTURE_2D, "Tex_Helio_HDR");
    hdrColor_.Storage2D(1, GL_RGBA16F, width_, height_);
    hdrColor_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    hdrColor_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    hdrColor_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    hdrColor_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    depthTex_.Create(GL_TEXTURE_2D, "Tex_Helio_Depth");
    depthTex_.Storage2D(1, GL_DEPTH_COMPONENT32F, width_, height_);

    hdrFbo_.Create("FBO_Helio_HDR");
    hdrFbo_.AttachTexture(GL_COLOR_ATTACHMENT0, hdrColor_.Id());
    hdrFbo_.AttachTexture(GL_DEPTH_ATTACHMENT, depthTex_.Id());
    const GLenum db[1] = {GL_COLOR_ATTACHMENT0};
    glNamedFramebufferDrawBuffers(hdrFbo_.Id(), 1, db);

    ldrColor_.Create(GL_TEXTURE_2D, "Tex_Helio_LDR");
    ldrColor_.Storage2D(1, GL_RGBA8, width_, height_);
    ldrColor_.Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    ldrColor_.Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ldrColor_.Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    ldrColor_.Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    ldrFbo_.Create("FBO_Helio_LDR");
    ldrFbo_.AttachTexture(GL_COLOR_ATTACHMENT0, ldrColor_.Id());
    glNamedFramebufferDrawBuffers(ldrFbo_.Id(), 1, db);
    if (!hdrFbo_.IsComplete() || !ldrFbo_.IsComplete()) {
        Logger::Instance().Error("HelioclastRenderer FBO incomplete after AllocateTargets");
    }
}

void HelioclastRenderer::BuildProceduralMeshes() {
    deckMesh_.Upload("Helio_ObsidianDeck", MakeDiscMesh(HelioclastSim::kArenaRadius, 64, 0.0f, 4.2f));
    ringMesh_.Upload("Helio_AstrolabeRing", MakeRingMesh(HelioclastSim::kArenaRadius + 2.8f, HelioclastSim::kArenaRadius + 5.6f, 72, 0.95f));
    boxMesh_.Upload("Helio_Box", MakeBoxMesh());
    prismMesh_.Upload("Helio_Prism", MakePrismMesh());
    sphereMesh_.Upload("Helio_Sphere", MakeSphereMesh());
    {
        render::MeshData pedObj;
        if (render::ProceduralMesh::LoadObjData("helio_pedestal.obj", pedObj)) {
            pedestalMesh_.Upload("Helio_Pedestal_OBJ", pedObj);
        } else {
            pedestalMesh_.Upload("Helio_Pedestal", MakePedestalMesh());
        }
    }
    obeliskMesh_.Upload("Helio_Obelisk", MakeObeliskMesh());
    obeliskLanternMesh_.Upload("Helio_ObeliskLantern", MakeObeliskLanternMesh());
    portalArchMesh_.Upload("Helio_PortalArch", MakePortalArchMesh());
    chevronMesh_.Upload("Helio_Chevron", MakeChevronMesh());
    collarMesh_.Upload("Helio_Collar", MakeRingMesh(1.95f, 2.38f, 24, 0.16f));
    groundHaloMesh_.Upload("Helio_GroundHalo", MakeRingMesh(0.82f, 1.0f, 28, 0.05f));
    roadNodeMesh_.Upload("Helio_RoadNode", MakeDiscMesh(3.45f, 24, 0.065f, 0.12f));
    {
        render::MeshData bmd;
        AppendCylinder(bmd, {0.0f, 0.0f, 0.0f}, 0.85f, 0.65f, 1.15f, 8);
        AppendOctaCrystal(bmd, {0.0f, 1.55f, 0.0f}, 0.45f, 0.85f);
        roadBollardMesh_.Upload("Helio_RoadBollard", bmd);
    }

    emitterTurretMesh_.Upload("Helio_EmitterTurret", MakeEmitterTurretMesh());
    mirrorHeadMesh_.Upload("Helio_MirrorHead", MakeMirrorHeadMesh());
    mirrorGlassMesh_.Upload("Helio_MirrorGlass", MakeMirrorGlassMesh());
    prismHeadMesh_.Upload("Helio_PrismHead", MakePrismHeadMesh());
    prismCrystalMesh_.Upload("Helio_PrismCrystal", MakePrismCrystalMesh());
    condenserHeadMesh_.Upload("Helio_CondenserHead", MakeCondenserHeadMesh());
    condenserLensMesh_.Upload("Helio_CondenserLens", MakeCondenserLensMesh());
    collectorHeadMesh_.Upload("Helio_CollectorHead", MakeCollectorHeadMesh());
    collectorWingsMesh_.Upload("Helio_CollectorWings", MakeCollectorWingsMesh());
    ampHeadMesh_.Upload("Helio_AmpHead", MakeAmpHeadMesh());
    ampBladesMesh_.Upload("Helio_AmpBlades", MakeAmpBladesMesh());

    shardMesh_.Upload("Helio_EnemyShard", MakeShardEnemyMesh());
    hulkMesh_.Upload("Helio_EnemyHulk", MakeHulkEnemyMesh());
    wraithMesh_.Upload("Helio_EnemyWraith", MakeWraithEnemyMesh());
    hydraMesh_.Upload("Helio_EnemyHydra", MakeHydraEnemyMesh());
    {
        render::MeshData cruiserObj;
        if (render::ProceduralMesh::LoadObjData("helio_cruiser.obj", cruiserObj)) {
            stalkerMesh_.Upload("Helio_EnemyStalker_OBJ", cruiserObj);
            sprinterMesh_.Upload("Helio_EnemySprinter_OBJ", cruiserObj);
        } else {
            stalkerMesh_.Upload("Helio_EnemyStalker", MakeStalkerEnemyMesh());
            sprinterMesh_.Upload("Helio_EnemySprinter", MakeSprinterEnemyMesh());
        }
        render::MeshData bossObj;
        if (render::ProceduralMesh::LoadObjData("eclipse_sovereign.obj", bossObj)) {
            bossBodyMesh_.Upload("Helio_EclipseSovereign_OBJ", bossObj);
            Logger::Instance().Info("Loaded Blender 3D Dreadnought mesh: eclipse_sovereign.obj (" +
                                    std::to_string(bossObj.indices.size() / 3u) + " tris)");
        } else {
            bossBodyMesh_.Upload("Helio_EnemyBoss", MakeBossBodyMesh());
        }
    }
    enemyCoreMesh_.Upload("Helio_EnemyCore", MakeEnemyCoreMesh());
    enemyWingMesh_.Upload("Helio_EnemyWing", MakeEnemyWingMesh());
}

const render::ProceduralMesh& HelioclastRenderer::ConstructHeadMesh(ConstructKind kind) const noexcept {
    switch (kind) {
        case ConstructKind::HeliostatMirror:  return mirrorHeadMesh_;
        case ConstructKind::DispersionPrism:  return prismHeadMesh_;
        case ConstructKind::FresnelCondenser: return condenserHeadMesh_;
        case ConstructKind::PhotoCollector:   return collectorHeadMesh_;
        case ConstructKind::DiffractionAmp:   return ampHeadMesh_;
        default:                              return collarMesh_;
    }
}

void HelioclastRenderer::SpawnParticles(const std::vector<HelioParticleEvent>& events) {
    for (const auto& ev : events) {
        if (particles_.size() >= 1500) particles_.erase(particles_.begin());
        ActiveHelioParticle p;
        p.pos = ev.pos;
        p.vel = ev.vel;
        p.color = ev.color;
        p.size = ev.size;
        p.life = ev.life;
        p.kind = ev.kind;
        particles_.push_back(p);
    }
}

void HelioclastRenderer::StepParticles(float dt) {
    for (size_t i = 0; i < particles_.size();) {
        auto& p = particles_[i];
        p.age += dt;
        if (p.age >= p.life) {
            particles_.erase(particles_.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        p.pos += p.vel * dt;
        if (p.kind == 0) {
            p.vel.y -= 14.0f * dt;
            p.vel *= std::max(0.0f, 1.0f - dt * 1.4f);
        }
        ++i;
    }
}

void HelioclastRenderer::DrawMesh(
    const render::ProceduralMesh& mesh,
    const glm::mat4& model,
    const glm::vec3& albedo, float rough,
    const glm::vec3& emissive, float metal, uint32_t mode) {
    rhi::ObjectUBO obj{};
    obj.model = model;
    obj.baseColorRough = glm::vec4(albedo, rough);
    obj.emissiveMetal = glm::vec4(emissive, metal);
    obj.entityFlags = glm::uvec4(1u, mode, 0u, 0u);
    uboObject_.SubData(0, sizeof(obj), &obj);
    mesh.Draw();
}

void HelioclastRenderer::RenderFrame(
    const HelioclastSim& sim,
    const Camera& camera,
    const RenderConfig& config,
    double simTime,
    rhi::ShaderManager& shaders,
    render::PostFxPasses& postFx,
    rhi::GpuProfiler* profiler,
    const HelioRenderOverlay* overlay) {
    if (!initialized_) return;

    rhi::CameraUBO camUbo{};
    camUbo.view = camera.GetView();
    camUbo.proj = camera.GetReversedZProj();
    camUbo.viewProj = camUbo.proj * camUbo.view;
    camUbo.invViewProj = glm::inverse(camUbo.viewProj);
    camUbo.cameraPosNear = glm::vec4(camera.Position(), camera.NearPlane());
    camUbo.viewportFarTime = glm::vec4(static_cast<float>(width_), static_cast<float>(height_),
                                       camera.FarPlane(), static_cast<float>(simTime));
    uboCamera_.SubData(0, sizeof(camUbo), &camUbo);

    float sunA = sim.SunAngleDeg() * (kPi / 180.0f);
    glm::vec3 sunDir = glm::normalize(glm::vec3(std::cos(sunA) * 0.75f, 0.58f, std::sin(sunA) * 0.75f));
    rhi::LightingUBO lightUbo{};
    lightUbo.sunDirIntensity = glm::vec4(sunDir, 3.4f);
    lightUbo.sunColor = glm::vec4(1.0f, 0.92f, 0.78f, 0.0f);
    lightUbo.featureFlags = glm::vec4(
        config.enableIBL ? 1.0f : 0.0f,
        config.enableGTAO ? 1.0f : 0.0f,
        config.enableVolumetrics ? 1.0f : 0.0f,
        static_cast<float>(static_cast<int>(config.quality)));
    uboLighting_.SubData(0, sizeof(lightUbo), &lightUbo);

    rhi::PostFxUBO pfxUbo{};
    pfxUbo.params = glm::vec4(config.exposure, config.enableAgX ? 1.0f : 0.0f, 0.0f, 0.0f);
    pfxUbo.nearFarBloom = glm::vec4(camera.NearPlane(), camera.FarPlane(),
                                    config.enableBloom ? 1.0f : 0.0f, config.bloomMix * 1.4f);
    pfxUbo.cinematicFx = glm::vec4(config.visorOpen, config.visorGlitch,
                                   config.lightningFlash, config.lightningAzimuth);
    uboPostFx_.SubData(0, sizeof(pfxUbo), &pfxUbo);

    // Upload SSBO_HelioBeams for analytical obsidian floor reflections
    HelioBeamsSsboData ssboData{};
    const auto& beams = sim.Beams();
    ssboData.beamCount = static_cast<uint32_t>(std::min<size_t>(beams.size(), 96));
    for (uint32_t i = 0; i < ssboData.beamCount; ++i) {
        const auto& b = beams[i];
        ssboData.beams[i].startEndXZ = glm::vec4(b.startXZ.x, b.startXZ.y, b.endXZ.x, b.endXZ.y);
        ssboData.beams[i].colorPower = glm::vec4(SpectrumToColor(b.spectrum), b.power);
    }
    const auto& reacts = sim.Reactions();
    ssboData.reactCount = static_cast<uint32_t>(std::min<size_t>(reacts.size(), 24));
    for (uint32_t i = 0; i < ssboData.reactCount; ++i) {
        ssboData.reactions[i].posKindPower = glm::vec4(
            reacts[i].posXZ.x, reacts[i].posXZ.y, static_cast<float>(reacts[i].kind), reacts[i].power);
    }
    ssboBeams_.SubData(0, sizeof(ssboData), &ssboData);

    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboCamera, uboCamera_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboLighting, uboLighting_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboObject, uboObject_.Id());
    glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboPostFx, uboPostFx_.Id());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, rhi::kSsboHelioBeams, ssboBeams_.Id());

    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_.Id());
    glViewport(0, 0, width_, height_);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glClearColor(0.010f, 0.014f, 0.032f, 1.0f);
    glClearDepth(0.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // 1. Render Opaque Foundry Geometry into Reversed-Z HDR FBO FIRST (so Sky uses Early-Z depth==0 rejection!)
    if (profiler) profiler->BeginPass("Helio_Geometry");
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GREATER);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE); // Procedural meshes are solid from all angles; prevents inverted-cap culling!

    if (GLuint progFoundry = shaders.Get("helio_foundry")) {
        glUseProgram(progFoundry);

        // Customizable Foundry Deck Palette (0=Obsidian Gold, 1=Cobalt Titanium, 2=Crimson Forge, 3=Astral Pearl)
        struct FoundryPalette {
            glm::vec3 deckCol;
            glm::vec3 ring1Col, ring1Emi;
            glm::vec3 ring2Col, ring2Emi;
            glm::vec3 obeliskCol, lanternCol, lanternEmi;
            glm::vec3 padCol, padEmi;
            glm::vec3 curbCol, curbEmi;
        };
        static constexpr FoundryPalette kPalettes[4] = {
            // 0: Obsidian Gold (Classic Directorate Foundry)
            {{0.018f, 0.023f, 0.036f}, {0.72f, 0.56f, 0.22f}, {0.20f, 0.14f, 0.04f},
             {0.18f, 0.62f, 0.85f}, {0.08f, 0.30f, 0.45f},
             {0.10f, 0.12f, 0.18f}, {1.00f, 0.82f, 0.32f}, {1.35f, 0.92f, 0.28f},
             {0.72f, 0.56f, 0.20f}, {0.55f, 0.42f, 0.12f},
             {0.76f, 0.60f, 0.34f}, {0.42f, 0.26f, 0.08f}},
            // 1: Deep Cobalt Titanium (Orbital Vanguard)
            {{0.030f, 0.070f, 0.140f}, {0.52f, 0.78f, 0.98f}, {0.16f, 0.36f, 0.64f},
             {0.22f, 0.92f, 0.82f}, {0.10f, 0.52f, 0.48f},
             {0.12f, 0.20f, 0.32f}, {0.32f, 0.94f, 1.00f}, {0.48f, 1.45f, 1.85f},
             {0.28f, 0.78f, 0.98f}, {0.22f, 0.64f, 0.95f},
             {0.46f, 0.68f, 0.86f}, {0.16f, 0.42f, 0.68f}},
            // 2: Crimson Forge (Defector Overdrive)
            {{0.092f, 0.024f, 0.030f}, {0.92f, 0.28f, 0.20f}, {0.46f, 0.10f, 0.06f},
             {0.96f, 0.58f, 0.16f}, {0.52f, 0.22f, 0.05f},
             {0.18f, 0.09f, 0.11f}, {1.00f, 0.32f, 0.24f}, {1.85f, 0.42f, 0.28f},
             {0.92f, 0.30f, 0.20f}, {0.78f, 0.22f, 0.12f},
             {0.72f, 0.28f, 0.22f}, {0.52f, 0.16f, 0.10f}},
            // 3: Astral Pearl (Solar Citadel)
            {{0.175f, 0.185f, 0.215f}, {0.94f, 0.88f, 0.74f}, {0.38f, 0.34f, 0.24f},
             {0.58f, 0.86f, 1.00f}, {0.26f, 0.52f, 0.72f},
             {0.34f, 0.36f, 0.42f}, {0.96f, 0.98f, 1.00f}, {1.45f, 1.50f, 1.75f},
             {0.92f, 0.84f, 0.54f}, {0.72f, 0.66f, 0.38f},
             {0.84f, 0.80f, 0.72f}, {0.46f, 0.42f, 0.32f}}
        };
        const FoundryPalette& pal = kPalettes[std::clamp(config.foundryTheme, 0, 3)];

        // Observatory Deck (passes pal.ring1Col for themed astrolabe inlays)
        DrawMesh(deckMesh_, glm::mat4(1.0f), pal.deckCol, 0.10f, pal.ring1Col, 0.35f, 0u);

        // Triple Rotating Orbital Astrolabe Rings + Stepped Balustrade
        glm::mat4 r1 = glm::rotate(glm::mat4(1.0f), static_cast<float>(simTime) * 0.10f, glm::vec3(0, 1, 0));
        DrawMesh(ringMesh_, glm::translate(r1, glm::vec3(0, -1.2f, 0)), pal.ring1Col, 0.22f, pal.ring1Emi, 0.9f, 1u);
        glm::mat4 r2 = glm::rotate(glm::mat4(1.0f), -static_cast<float>(simTime) * 0.07f, glm::vec3(0, 1, 0));
        r2 = glm::rotate(r2, 0.18f, glm::vec3(1, 0, 0));
        DrawMesh(ringMesh_, glm::scale(r2, glm::vec3(1.16f, 0.7f, 1.16f)), pal.ring2Col, 0.20f, pal.ring2Emi, 0.75f, 1u);
        glm::mat4 r3 = glm::rotate(glm::mat4(1.0f), static_cast<float>(simTime) * 0.05f, glm::vec3(0, 1, 0));
        r3 = glm::rotate(r3, -0.14f, glm::vec3(0, 0, 1));
        DrawMesh(ringMesh_, glm::scale(r3, glm::vec3(1.28f, 0.5f, 1.28f)), pal.ring1Col * 0.65f, 0.28f, pal.ring1Emi * 0.8f, 0.85f, 1u);

        // 12 Perimeter Orbital Pylons + AI Arena Interior Monoliths (Dark Shaft + Glowing Lantern)
        for (int p = 0; p < 12; ++p) {
            float a = static_cast<float>(p) * (2.0f * kPi / 12.0f) + 0.2618f;
            glm::mat4 pm = glm::translate(glm::mat4(1.0f), glm::vec3(std::cos(a) * (HelioclastSim::kArenaRadius + 1.0f), -0.6f, std::sin(a) * (HelioclastSim::kArenaRadius + 1.0f)));
            pm = glm::rotate(pm, -a, glm::vec3(0, 1, 0));
            DrawMesh(obeliskMesh_, pm, pal.obeliskCol, 0.30f, pal.ring1Emi * 0.3f, 0.65f, 1u);
            DrawMesh(obeliskLanternMesh_, pm, pal.lanternCol, 0.06f, pal.lanternEmi, 0.35f, 3u);
        }
        for (const auto& pil : sim.ArenaPillarsXZ()) {
            glm::mat4 pm = glm::translate(glm::mat4(1.0f), glm::vec3(pil.x, 0.0f, pil.y));
            pm = glm::scale(pm, glm::vec3(0.92f, 1.0f, 0.92f));
            DrawMesh(obeliskMesh_, pm, pal.obeliskCol * 1.15f, 0.25f, pal.ring2Emi * 0.4f, 0.75f, 1u);
            DrawMesh(obeliskLanternMesh_, pm, pal.ring2Col, 0.06f, pal.ring2Emi * 3.2f, 0.35f, 3u);
        }

        // Tactical Build Sockets alongside lane bends
        for (const auto& pad : sim.TacticalPadsXZ()) {
            glm::mat4 gm = glm::translate(glm::mat4(1.0f), glm::vec3(pad.x, 0.06f, pad.y));
            gm = glm::scale(gm, glm::vec3(3.1f, 1.0f, 3.1f));
            DrawMesh(groundHaloMesh_, gm, pal.padCol, 0.22f, pal.padEmi, 0.90f, 1u);
        }

        // Central Solar Heart Astrolabe Pedestal (counter-rotating gyroscope rings)
        DrawMesh(pedestalMesh_, glm::scale(glm::mat4(1.0f), glm::vec3(2.35f, 1.45f, 2.35f)),
                 pal.ring1Col * 0.85f, 0.25f, pal.ring1Emi * 1.2f, 0.92f, 1u);
        for (int g = 0; g < 2; ++g) {
            glm::mat4 gm = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 3.6f, 0.0f));
            gm = glm::rotate(gm, static_cast<float>(simTime) * (g == 0 ? 0.85f : -1.1f), glm::vec3(g == 0 ? 1 : 0, 1, g == 1 ? 1 : 0));
            gm = glm::scale(gm, glm::vec3(2.5f + static_cast<float>(g) * 0.52f));
            DrawMesh(collarMesh_, gm, pal.ring1Col, 0.20f, pal.ring1Emi * 2.2f, 0.94f, 1u);
        }

        // Crystal-Clear Walled Enemy Road: Carved Crimson-Stone Roadbed + Seamless Corner Nodes + Sandstone-Gold Curbs + Marching Arrows
        for (const auto& lane : sim.Lanes()) {
            if (!lane.empty()) {
                glm::vec2 sp = lane[0];
                glm::vec2 dir = lane.size() > 1 ? glm::normalize(lane[1] - lane[0]) : glm::vec2(0, 1);
                float ang = std::atan2(dir.x, dir.y);
                glm::mat4 pm = glm::translate(glm::mat4(1.0f), glm::vec3(sp.x, 0.0f, sp.y));
                pm = glm::rotate(pm, ang, glm::vec3(0, 1, 0));
                pm = glm::scale(pm, glm::vec3(1.28f));
                DrawMesh(portalArchMesh_, pm, {0.32f, 0.12f, 0.22f}, 0.24f, {1.45f, 0.24f, 0.36f}, 0.72f, 1u);
            }
            for (size_t wi = 1; wi + 1 < lane.size(); ++wi) {
                // Seamless circular road junction disc elevated slightly above roadbed to hide bend seams cleanly
                glm::mat4 nm = glm::translate(glm::mat4(1.0f), glm::vec3(lane[wi].x, 0.022f, lane[wi].y));
                DrawMesh(roadNodeMesh_, nm, {0.26f, 0.10f, 0.10f}, 0.35f, {0.36f, 0.12f, 0.08f}, 0.20f, 1u);

                // Sculpted corner bollard on the outside of the bend
                glm::vec2 inDir = glm::normalize(lane[wi] - lane[wi - 1]);
                glm::vec2 outDir = glm::normalize(lane[wi + 1] - lane[wi]);
                glm::vec2 bis = inDir - outDir;
                if (glm::length(bis) > 0.05f) {
                    glm::vec2 bp = lane[wi] + glm::normalize(bis) * 4.1f;
                    glm::mat4 bm = glm::translate(glm::mat4(1.0f), glm::vec3(bp.x, 0.0f, bp.y));
                    DrawMesh(roadBollardMesh_, bm, {0.78f, 0.62f, 0.34f}, 0.28f, {0.85f, 0.48f, 0.16f}, 0.78f, 1u);
                }
            }
            for (size_t wi = 0; wi + 1 < lane.size(); ++wi) {
                glm::vec2 a = lane[wi], b = lane[wi + 1];
                glm::vec2 mid = 0.5f * (a + b);
                float len = glm::length(b - a);
                float ang = std::atan2(b.x - a.x, b.y - a.y);
                glm::vec2 dir = (len > 1e-4f) ? (b - a) / len : glm::vec2(0, 1);
                glm::vec2 perp(-dir.y, dir.x);
                float zStagger = 0.0025f * static_cast<float>(wi & 1u);

                // High-contrast carved crimson-amber roadbed (mode 4u, staggered Y prevents bend Z-fighting!)
                glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(mid.x, 0.05f + zStagger, mid.y));
                m = glm::rotate(m, ang, glm::vec3(0, 1, 0));
                m = glm::scale(m, glm::vec3(6.2f, 0.06f, len));
                DrawMesh(boxMesh_, m, {0.26f, 0.10f, 0.10f}, 0.35f, {0.85f, 0.36f, 0.14f}, 0.22f, 4u);

                // Tall sculpted curb walls along both sides of the road (themed!)
                for (float side : {-1.0f, 1.0f}) {
                    glm::vec2 rMid = mid + perp * (side * 3.38f);
                    glm::mat4 rm = glm::translate(glm::mat4(1.0f), glm::vec3(rMid.x, 0.29f + zStagger, rMid.y));
                    rm = glm::rotate(rm, ang, glm::vec3(0, 1, 0));
                    rm = glm::scale(rm, glm::vec3(0.72f, 0.58f, len));
                    DrawMesh(boxMesh_, rm, pal.curbCol, 0.30f, pal.curbEmi, 0.72f, 1u);
                }

                // Twin bright marching directional chevrons flowing toward the Solar Heart
                for (int ci = 0; ci < 2; ++ci) {
                    float u = std::fmod(static_cast<float>(simTime) * 0.45f + static_cast<float>(ci) * 0.50f + static_cast<float>(wi) * 0.21f, 1.0f);
                    glm::vec2 chPos = glm::mix(a, b, u);
                    glm::mat4 cm = glm::translate(glm::mat4(1.0f), glm::vec3(chPos.x, 0.16f, chPos.y));
                    cm = glm::rotate(cm, ang, glm::vec3(0, 1, 0));
                    cm = glm::scale(cm, glm::vec3(1.65f));
                    DrawMesh(chevronMesh_, cm, {1.0f, 0.86f, 0.38f}, 0.18f, {1.65f, 0.92f, 0.28f}, 0.4f, 1u);
                }
            }
        }

        // Solar Emitter Turrets (tinted cleanly by active Hangar Foundry Theme!)
        const glm::vec3 turretCol = glm::mix(glm::vec3(0.65f, 0.50f, 0.22f), pal.ring1Col, 0.55f);
        const glm::vec3 turretGlow = glm::mix(glm::vec3(0.95f, 0.70f, 0.24f), pal.ring2Col, 0.50f);
        for (const auto& em : sim.Emitters()) {
            float ang = std::atan2(em.dirXZ.x, em.dirXZ.y);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(em.posXZ.x, 0.0f, em.posXZ.y));
            m = glm::rotate(m, ang, glm::vec3(0, 1, 0));
            DrawMesh(emitterTurretMesh_, m, turretCol, 0.28f, turretGlow, 0.88f, 1u);
        }

        // Placed Multi-Part, Multi-Material Optical Constructs (1.35x Scale, theme-synced)
        const glm::vec3 pedBaseCol = glm::mix(glm::vec3(0.14f, 0.16f, 0.22f), pal.deckCol * 2.2f, 0.45f);
        const glm::vec3 headAccent = glm::mix(glm::vec3(0.72f, 0.56f, 0.24f), pal.ring1Col, 0.48f);
        for (const auto& c : sim.Constructs()) {
            bool sel = (c.id == sim.SelectedConstructId());
            int totalTiers = c.pathTier[0] + c.pathTier[1] + c.pathTier[2];

            glm::mat4 base = glm::translate(glm::mat4(1.0f), glm::vec3(c.posXZ.x, 0.0f, c.posXZ.y));
            base = glm::scale(base, glm::vec3(1.32f, 1.25f, 1.32f));
            DrawMesh(pedestalMesh_, base,
                     pedBaseCol, 0.32f,
                     sel ? glm::vec3(0.95f, 0.78f, 0.25f) : (pal.ring1Col * 0.14f), 0.78f, 1u);

            glm::mat4 head = glm::translate(glm::mat4(1.0f), glm::vec3(c.posXZ.x, 1.06f, c.posXZ.y));
            head = glm::rotate(head, -c.yawRad + kPi * 0.5f, glm::vec3(0, 1, 0));
            head = glm::scale(head, glm::vec3(1.32f));

            if (c.kind == ConstructKind::HeliostatMirror) {
                DrawMesh(mirrorHeadMesh_, head, headAccent, 0.22f, headAccent * 0.28f, 0.90f, 1u);
                DrawMesh(mirrorGlassMesh_, head, {0.90f, 0.96f, 1.00f}, 0.04f,
                         glm::vec3(0.32f, 0.52f, 0.72f) + c.hitFlash * 0.7f, 0.96f, 3u);
            } else if (c.kind == ConstructKind::DispersionPrism) {
                DrawMesh(prismHeadMesh_, head, {0.76f, 0.58f, 0.22f}, 0.24f, {0.24f, 0.16f, 0.05f}, 0.92f, 1u);
                float bob = 0.22f * std::sin(static_cast<float>(simTime) * 2.8f + static_cast<float>(c.id));
                glm::mat4 cryM = glm::translate(head, glm::vec3(0.0f, bob, 0.0f));
                cryM = glm::rotate(cryM, static_cast<float>(simTime) * 0.9f, glm::vec3(0, 1, 0));
                DrawMesh(prismCrystalMesh_, cryM, {0.45f, 0.96f, 1.0f}, 0.04f,
                         glm::vec3(0.36f, 1.05f, 1.35f) * 1.15f, 0.35f, 3u);
            } else if (c.kind == ConstructKind::FresnelCondenser) {
                DrawMesh(condenserHeadMesh_, head, {0.68f, 0.48f, 0.20f}, 0.26f, {0.22f, 0.14f, 0.05f}, 0.88f, 1u);
                float pulse = 0.85f + 0.25f * std::sin(static_cast<float>(simTime) * 4.5f + static_cast<float>(c.id));
                DrawMesh(condenserLensMesh_, head, {1.0f, 0.84f, 0.32f}, 0.06f,
                         glm::vec3(1.25f, 0.82f, 0.24f) * pulse, 0.45f, 3u);
            } else if (c.kind == ConstructKind::PhotoCollector) {
                DrawMesh(collectorHeadMesh_, head, {0.62f, 0.48f, 0.22f}, 0.28f, {0.18f, 0.12f, 0.04f}, 0.88f, 1u);
                float spin = static_cast<float>(simTime) * (0.4f + c.incomingPower * 0.05f);
                glm::mat4 wingM = glm::rotate(head, spin, glm::vec3(0, 1, 0));
                DrawMesh(collectorWingsMesh_, wingM, {0.14f, 0.56f, 0.96f}, 0.08f,
                         glm::vec3(0.14f, 0.72f, 1.25f) * (0.55f + c.incomingPower * 0.04f), 0.72f, 3u);
            } else if (c.kind == ConstructKind::DiffractionAmp) {
                DrawMesh(ampHeadMesh_, head, {0.58f, 0.46f, 0.20f}, 0.26f, {0.16f, 0.12f, 0.04f}, 0.88f, 1u);
                DrawMesh(ampBladesMesh_, head, {0.22f, 0.96f, 0.68f}, 0.05f,
                         glm::vec3(0.22f, 1.15f, 0.72f) * 1.05f, 0.40f, 3u);
            } else {
                DrawMesh(collarMesh_, glm::translate(head, glm::vec3(0, 0.65f, 0)), {0.82f, 0.64f, 0.22f}, 0.18f, {0.65f, 0.42f, 0.12f}, 0.92f, 1u);
            }

            // Tier Evolution Collar & Crown Ring
            if (totalTiers >= 2) {
                glm::mat4 cm = glm::translate(glm::mat4(1.0f), glm::vec3(c.posXZ.x, 1.15f, c.posXZ.y));
                cm = glm::scale(cm, glm::vec3(1.25f));
                DrawMesh(collarMesh_, cm, {0.95f, 0.74f, 0.22f}, 0.18f, {0.95f, 0.62f, 0.16f}, 0.92f, 1u);
            }
            if (totalTiers >= 4) {
                glm::mat4 crown = glm::translate(glm::mat4(1.0f), glm::vec3(c.posXZ.x, 4.8f, c.posXZ.y));
                crown = glm::rotate(crown, static_cast<float>(simTime) * 1.6f, glm::vec3(0, 1, 0));
                crown = glm::scale(crown, glm::vec3(0.95f));
                DrawMesh(collarMesh_, crown, {0.42f, 0.92f, 1.0f}, 0.12f, {0.45f, 0.95f, 1.25f}, 0.85f, 3u);
            }

            if (sel) {
                glm::mat4 selRing = glm::translate(glm::mat4(1.0f), glm::vec3(c.posXZ.x, 0.16f, c.posXZ.y));
                selRing = glm::scale(selRing, glm::vec3(4.2f, 1.2f, 4.2f));
                DrawMesh(groundHaloMesh_, selRing, {1.0f, 0.85f, 0.25f}, 0.18f, {1.6f, 1.25f, 0.30f}, 0.8f, 1u);
            }
        }

        // Draggable 3D Golden Aim Handle for directional Selected Constructs (skip Collector & auto-spinning Singularity!)
        if (overlay && overlay->showAimHandle) {
            if (const auto* sel = sim.FindConstruct(sim.SelectedConstructId())) {
                if (sel->kind != ConstructKind::PhotoCollector && sel->kind != ConstructKind::ApexSingularity) {
                    glm::vec2 p0 = sel->posXZ;
                    glm::vec2 p1 = overlay->aimHandlePosXZ;
                    glm::vec2 mid = 0.5f * (p0 + p1);
                    float len = glm::length(p1 - p0);
                    float ang = std::atan2(p1.x - p0.x, p1.y - p0.y);
                    glm::mat4 rod = glm::translate(glm::mat4(1.0f), glm::vec3(mid.x, 2.2f, mid.y));
                    rod = glm::rotate(rod, ang, glm::vec3(0, 1, 0));
                    rod = glm::scale(rod, glm::vec3(0.22f, 0.22f, std::max(len, 0.5f)));
                    DrawMesh(boxMesh_, rod, {1.0f, 0.82f, 0.22f}, 0.2f, {1.4f, 1.05f, 0.25f}, 0.9f, 1u);

                    float pulse = 0.95f + 0.15f * std::sin(static_cast<float>(simTime) * 6.0f);
                    glm::mat4 orb = glm::translate(glm::mat4(1.0f), glm::vec3(p1.x, 2.2f, p1.y));
                    orb = glm::scale(orb, glm::vec3(0.95f * pulse));
                    DrawMesh(sphereMesh_, orb, {1.0f, 0.86f, 0.28f}, 0.12f, {2.0f, 1.55f, 0.35f}, 0.9f, 1u);
                }
            }
        }

        // Distinct Multi-Material Articulated Enemies + Eclipse Sovereign Boss
        for (const auto& e : sim.Enemies()) {
            glm::vec3 hullCol(0.14f, 0.15f, 0.22f);
            glm::vec3 coreCol(1.00f, 0.65f, 0.20f);
            const render::ProceduralMesh* mesh = &shardMesh_;
            if (e.kind == AnomalyKind::BasaltHulk) {
                hullCol = {0.26f, 0.10f, 0.08f}; coreCol = {1.35f, 0.26f, 0.10f}; mesh = &hulkMesh_;
            } else if (e.kind == AnomalyKind::PhaseWraith) {
                hullCol = {0.08f, 0.18f, 0.34f}; coreCol = {0.24f, 0.82f, 1.55f}; mesh = &wraithMesh_;
            } else if (e.kind == AnomalyKind::HydraCluster) {
                hullCol = {0.08f, 0.26f, 0.16f}; coreCol = {0.22f, 1.25f, 0.48f}; mesh = &hydraMesh_;
            } else if (e.kind == AnomalyKind::UmbraStalker) {
                hullCol = {0.18f, 0.08f, 0.26f}; coreCol = {1.15f, 0.42f, 1.35f}; mesh = &stalkerMesh_;
            } else if (e.kind == AnomalyKind::ChromeSprinter) {
                hullCol = {0.58f, 0.64f, 0.74f}; coreCol = {0.65f, 0.92f, 1.25f}; mesh = &sprinterMesh_;
            } else if (e.kind == AnomalyKind::EclipseSovereign) {
                hullCol = {0.11f, 0.12f, 0.16f}; // Heavy brushed gunmetal-obsidian warship armor!
                coreCol = SpectrumToColor(e.bossWeakness) * 1.65f;
                mesh = &bossBodyMesh_;
            }
            const bool isBoss = (e.kind == AnomalyKind::EclipseSovereign);
            // Keep regular enemy armor shaded instead of washed-out neon; Boss uses mode 8u armored dreadnought shader!
            // Never wash out Boss Red/Green/Blue weakness color with white hitFlash!
            glm::vec3 emi = isBoss ? (coreCol * (1.0f + e.hitFlash * 0.35f)) : (coreCol * 0.24f + glm::vec3(e.hitFlash * 1.8f));
            if (e.meltTimer > 0.0f) emi += glm::vec3(0.85f, 0.45f, 0.05f);

            float tSim = static_cast<float>(simTime);
            float hoverY = (e.kind == AnomalyKind::PhaseWraith || isBoss)
                         ? (e.radius * (isBoss ? 1.15f : 1.05f) + 0.40f * std::sin(tSim * 2.6f + static_cast<float>(e.id)))
                         : (e.radius * 0.92f + 0.14f * std::abs(std::sin(tSim * 7.0f + static_cast<float>(e.id))));
            float sc = e.radius * (isBoss ? 1.68f : 1.28f);
            glm::mat4 em = glm::translate(glm::mat4(1.0f), glm::vec3(e.posXZ.x, hoverY, e.posXZ.y));
            em = glm::rotate(em, e.yawRad, glm::vec3(0, 1, 0));
            em = glm::scale(em, glm::vec3(sc));
            DrawMesh(*mesh, em, hullCol, isBoss ? 0.22f : 0.26f, emi, isBoss ? 0.92f : 0.78f, isBoss ? 8u : 2u);

            // Glowing crystal/reactor core inside every enemy (mode 3u)
            glm::mat4 coreM = glm::translate(em, isBoss ? glm::vec3(0.0f, 0.08f, 0.95f) : glm::vec3(0.0f, 0.22f, 0.15f));
            coreM = glm::rotate(coreM, tSim * 2.4f, glm::vec3(0, 1, 0));
            coreM = glm::scale(coreM, glm::vec3(isBoss ? 0.52f : 0.80f));
            DrawMesh(enemyCoreMesh_, coreM, coreCol, 0.05f, coreCol * 1.45f, 0.35f, 3u);

            // Articulated animated limbs / wings / orbiting shield shards
            if (e.kind == AnomalyKind::BasaltHulk) {
                for (int leg = -1; leg <= 1; leg += 2) {
                    float stride = std::sin(tSim * 7.0f + static_cast<float>(e.id)) * 0.45f * static_cast<float>(leg);
                    glm::mat4 lm = glm::translate(em, glm::vec3(static_cast<float>(leg) * 0.62f, -0.55f, stride));
                    DrawMesh(enemyWingMesh_, lm, {0.22f, 0.14f, 0.12f}, 0.30f, coreCol * 0.45f, 0.75f, 2u);
                }
            } else if (e.kind == AnomalyKind::UmbraStalker) {
                for (int w = -1; w <= 1; w += 2) {
                    float flap = std::sin(tSim * 9.5f + static_cast<float>(e.id)) * 0.42f;
                    glm::mat4 wm = glm::translate(em, glm::vec3(static_cast<float>(w) * 0.85f, 0.25f, -0.1f));
                    wm = glm::rotate(wm, flap * static_cast<float>(w), glm::vec3(0, 0, 1));
                    wm = glm::scale(wm, glm::vec3(1.1f, 0.45f, 1.35f));
                    DrawMesh(enemyWingMesh_, wm, hullCol, 0.20f, coreCol * 0.7f, 0.8f, 2u);
                }
            } else if (e.kind == AnomalyKind::PhaseWraith || e.kind == AnomalyKind::HydraCluster) {
                for (int sh = 0; sh < 3; ++sh) {
                    float a = tSim * 3.0f + static_cast<float>(sh) * (2.0f * kPi / 3.0f);
                    glm::mat4 sm = glm::translate(em, glm::vec3(std::cos(a) * 1.15f, 0.15f, std::sin(a) * 1.15f));
                    sm = glm::rotate(sm, -a, glm::vec3(0, 1, 0));
                    sm = glm::scale(sm, glm::vec3(0.55f));
                    DrawMesh(enemyCoreMesh_, sm, coreCol, 0.05f, coreCol * 1.2f, 0.35f, 3u);
                }
            }

            // Ground weakness-colored contact halo ring underneath every enemy
            glm::mat4 hm = glm::translate(glm::mat4(1.0f), glm::vec3(e.posXZ.x, 0.09f, e.posXZ.y));
            hm = glm::scale(hm, glm::vec3(e.radius * 1.45f, 1.0f, e.radius * 1.45f));
            DrawMesh(groundHaloMesh_, hm, coreCol, 0.15f, coreCol * 0.85f, 0.4f, 1u);

            if (e.kind == AnomalyKind::EclipseSovereign) {
                // Twin Aft Plasma Thruster Glows inside the dreadnought nacelles
                for (float side : {-0.40f, 0.40f}) {
                    glm::mat4 thrM = glm::translate(em, glm::vec3(side, 0.08f, -1.16f));
                    thrM = glm::scale(thrM, glm::vec3(0.24f, 0.24f, 0.36f));
                    DrawMesh(sphereMesh_, thrM, coreCol, 0.08f, coreCol * 1.9f, 0.2f, 3u);
                }

                // Twin Counter-Rotating Sleek Armored Coronal Shield Rings (orbiting cleanly outside the wings!)
                glm::mat4 bRing = glm::translate(glm::mat4(1.0f), glm::vec3(e.posXZ.x, hoverY + 0.35f, e.posXZ.y));
                bRing = glm::rotate(bRing, tSim * 1.4f, glm::vec3(0, 1, 0));
                bRing = glm::rotate(bRing, 0.32f, glm::vec3(1, 0, 0));
                bRing = glm::scale(bRing, glm::vec3(4.35f, 1.35f, 4.35f));
                DrawMesh(collarMesh_, bRing, {0.10f, 0.11f, 0.16f}, 0.16f, coreCol * 0.42f, 0.94f, 1u);

                glm::mat4 bRing2 = glm::translate(glm::mat4(1.0f), glm::vec3(e.posXZ.x, hoverY + 0.45f, e.posXZ.y));
                bRing2 = glm::rotate(bRing2, -tSim * 2.1f, glm::vec3(0, 1, 0));
                bRing2 = glm::rotate(bRing2, -0.44f, glm::vec3(0, 0, 1));
                bRing2 = glm::scale(bRing2, glm::vec3(3.80f, 1.20f, 3.80f));
                DrawMesh(collarMesh_, bRing2, {0.12f, 0.13f, 0.19f}, 0.18f, coreCol * 0.32f, 0.92f, 1u);

                // 4 Orbiting Armored Escort Cruisers
                for (int m = 0; m < 4; ++m) {
                    float a = tSim * 1.85f + static_cast<float>(m) * (kPi * 0.5f);
                    glm::vec3 mp(e.posXZ.x + std::cos(a) * 8.6f, hoverY + 0.4f * std::sin(tSim * 3.0f + static_cast<float>(m)), e.posXZ.y + std::sin(a) * 8.6f);
                    glm::mat4 escM = glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), mp), -a + kPi * 0.5f, glm::vec3(0, 1, 0)), glm::vec3(1.15f));
                    DrawMesh(stalkerMesh_, escM, {0.11f, 0.12f, 0.16f}, 0.22f, coreCol * 0.30f, 0.88f, 2u);
                }
            }
        }

    }
    if (profiler) profiler->EndPass();

    // 1b. Celestial Nebula, Starfield & Planet Veridia Sky Dome (Early-Z GL_EQUAL at z=0.0 skips all opaque deck pixels!)
    if (profiler) profiler->BeginPass("Helio_Sky");
    if (GLuint progSky = shaders.Get("helio_sky")) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_EQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glUseProgram(progSky);
        glBindVertexArray(fullscreenVao_.Id());
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthFunc(GL_GREATER);
    }
    if (profiler) profiler->EndPass();

    // 1c. Translucent Crimson NO-BUILD Corridor Ribbons + Holographic 3D Placement Ghost (blends over both deck & sky!)
    if (overlay && (overlay->showNoBuildZones || overlay->showGhost)) {
        if (GLuint progFoundry = shaders.Get("helio_foundry")) {
            glUseProgram(progFoundry);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_GREATER);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);

            if (overlay->showNoBuildZones) {
                for (const auto& lane : sim.Lanes()) {
                    for (size_t wi = 0; wi + 1 < lane.size(); ++wi) {
                        glm::vec2 a = lane[wi], b = lane[wi + 1];
                        glm::vec2 mid = 0.5f * (a + b);
                        float len = glm::length(b - a);
                        float ang = std::atan2(b.x - a.x, b.y - a.y);
                        glm::mat4 zm = glm::translate(glm::mat4(1.0f), glm::vec3(mid.x, 0.145f + 0.002f * static_cast<float>(wi & 1u), mid.y));
                        zm = glm::rotate(zm, ang, glm::vec3(0, 1, 0));
                        zm = glm::scale(zm, glm::vec3(12.6f, 0.02f, len));
                        DrawMesh(boxMesh_, zm, {1.0f, 0.18f, 0.14f}, 0.5f, {1.0f, 0.18f, 0.14f}, 0.0f, 7u);
                    }
                }
                glm::mat4 heartEx = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.11f, 0.0f));
                heartEx = glm::scale(heartEx, glm::vec3(11.5f, 1.0f, 11.5f));
                DrawMesh(groundHaloMesh_, heartEx, {1.0f, 0.18f, 0.14f}, 0.5f, {1.0f, 0.18f, 0.14f}, 0.0f, 7u);
            }

            if (overlay->showGhost) {
                glm::vec3 gCol = overlay->ghostValid ? glm::vec3(0.20f, 1.0f, 0.55f) : glm::vec3(1.0f, 0.22f, 0.20f);
                glm::mat4 gBase = glm::translate(glm::mat4(1.0f), glm::vec3(overlay->ghostPosXZ.x, 0.0f, overlay->ghostPosXZ.y));
                gBase = glm::scale(gBase, glm::vec3(1.32f, 1.25f, 1.32f));
                DrawMesh(pedestalMesh_, gBase, gCol, 0.2f, gCol * 0.7f, 0.5f, 6u);
                glm::mat4 gHead = glm::translate(glm::mat4(1.0f), glm::vec3(overlay->ghostPosXZ.x, 1.06f, overlay->ghostPosXZ.y));
                gHead = glm::rotate(gHead, -overlay->ghostYaw + kPi * 0.5f, glm::vec3(0, 1, 0));
                gHead = glm::scale(gHead, glm::vec3(1.32f));
                if (overlay->ghostKind == ConstructKind::ApexSingularity) {
                    glm::mat4 gs = glm::translate(glm::mat4(1.0f), glm::vec3(overlay->ghostPosXZ.x, 2.4f, overlay->ghostPosXZ.y));
                    gs = glm::scale(gs, glm::vec3(1.55f));
                    DrawMesh(sphereMesh_, gs, gCol, 0.15f, gCol * 1.1f, 0.5f, 6u);
                } else {
                    DrawMesh(ConstructHeadMesh(overlay->ghostKind), gHead, gCol, 0.2f, gCol * 0.9f, 0.5f, 6u);
                    if (overlay->ghostKind == ConstructKind::HeliostatMirror) {
                        DrawMesh(mirrorGlassMesh_, gHead, gCol, 0.1f, gCol * 1.1f, 0.4f, 6u);
                    } else if (overlay->ghostKind == ConstructKind::DispersionPrism) {
                        DrawMesh(prismCrystalMesh_, gHead, gCol, 0.1f, gCol * 1.1f, 0.4f, 6u);
                    } else if (overlay->ghostKind == ConstructKind::FresnelCondenser) {
                        DrawMesh(condenserLensMesh_, gHead, gCol, 0.1f, gCol * 1.1f, 0.4f, 6u);
                    } else if (overlay->ghostKind == ConstructKind::PhotoCollector) {
                        DrawMesh(collectorWingsMesh_, gHead, gCol, 0.1f, gCol * 1.1f, 0.4f, 6u);
                    } else if (overlay->ghostKind == ConstructKind::DiffractionAmp) {
                        DrawMesh(ampBladesMesh_, gHead, gCol, 0.1f, gCol * 1.1f, 0.4f, 6u);
                    }
                }
            }
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
    }

    // 2. Raymarched Singularity Cores (Central Solar Heart + Apex Singularities)
    if (profiler) profiler->BeginPass("Helio_Beams");
    if (GLuint progSing = shaders.Get("helio_singularity")) {
        glUseProgram(progSing);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);

        glm::mat4 hm = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 3.4f, 0.0f));
        hm = glm::scale(hm, glm::vec3(3.2f));
        rhi::ObjectUBO obj{};
        obj.model = hm;
        obj.baseColorRough = glm::vec4(0.95f, 0.36f, 0.04f, 0.2f);
        obj.emissiveMetal = glm::vec4(0.18f, 0.85f, 1.0f, 1.0f);
        uboObject_.SubData(0, sizeof(obj), &obj);
        sphereMesh_.Draw();

        for (const auto& c : sim.Constructs()) {
            if (c.kind != ConstructKind::ApexSingularity) continue;
            glm::mat4 am = glm::translate(glm::mat4(1.0f), glm::vec3(c.posXZ.x, 2.4f, c.posXZ.y));
            am = glm::scale(am, glm::vec3(2.1f));
            obj.model = am;
            obj.baseColorRough = glm::vec4(0.92f, 0.28f, 1.0f, 0.2f);
            obj.emissiveMetal = glm::vec4(1.0f, 0.78f, 0.22f, 1.0f);
            uboObject_.SubData(0, sizeof(obj), &obj);
            sphereMesh_.Draw();
        }
    }

    // 3. Volumetric Additive RGB Laser Beams (+ Orbital Strike Sky Pillar + Placement Preview Rays!)
    if (GLuint progBeam = shaders.Get("helio_beam")) {
        std::vector<BeamVertex> verts;
        verts.reserve(beams.size() * 12 + 128);
        auto appendBeam = [&](glm::vec3 s, glm::vec3 e, glm::vec4 cp, float halfW) {
            glm::vec3 dir = e - s;
            float len = glm::length(dir);
            if (len < 0.05f) return;
            dir /= len;
            glm::vec3 upAxis = (std::abs(dir.y) > 0.92f) ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
            glm::vec3 side = glm::normalize(glm::cross(dir, upAxis)) * halfW;
            // Clamp vertical half-height on horizontal beams so wide beams never clip into the y=0 deck!
            float orthoW = (std::abs(dir.y) > 0.92f) ? halfW : std::min(halfW, 1.42f);
            glm::vec3 ortho = glm::normalize(glm::cross(side, dir)) * orthoW;

            verts.push_back({s - side, cp, {0.0f, -1.0f}});
            verts.push_back({e - side, cp, {1.0f, -1.0f}});
            verts.push_back({e + side, cp, {1.0f,  1.0f}});
            verts.push_back({s - side, cp, {0.0f, -1.0f}});
            verts.push_back({e + side, cp, {1.0f,  1.0f}});
            verts.push_back({s + side, cp, {0.0f,  1.0f}});

            verts.push_back({s - ortho, cp, {0.0f, -1.0f}});
            verts.push_back({e - ortho, cp, {1.0f, -1.0f}});
            verts.push_back({e + ortho, cp, {1.0f,  1.0f}});
            verts.push_back({s - ortho, cp, {0.0f, -1.0f}});
            verts.push_back({e + ortho, cp, {1.0f,  1.0f}});
            verts.push_back({s + ortho, cp, {0.0f,  1.0f}});
        };

        for (const auto& b : beams) {
            appendBeam({b.startXZ.x, 1.65f, b.startXZ.y}, {b.endXZ.x, 1.65f, b.endXZ.y},
                       glm::vec4(SpectrumToColor(b.spectrum), std::max(b.power, 7.8f)), b.width * 0.65f);
        }
        // Emit Orbital Strike pillar BEFORE preview beams so it is never truncated, fading smoothly to 0!
        if (sim.OrbitalStrikeTimer() > 0.01f) {
            glm::vec2 op = sim.OrbitalStrikePosXZ();
            float fade = std::clamp(sim.OrbitalStrikeTimer() / 0.55f, 0.0f, 1.0f);
            float pwr = fade * fade * 28.0f;
            appendBeam({op.x, 0.0f, op.y}, {op.x, 75.0f, op.y}, glm::vec4(1.0f, 0.88f, 0.32f, pwr), 3.2f * (0.4f + 0.6f * fade));
        }
        if (overlay && overlay->showGhost) {
            for (const auto& pb : overlay->previewBeams) {
                appendBeam({pb.startXZ.x, 1.90f, pb.startXZ.y}, {pb.endXZ.x, 1.90f, pb.endXZ.y},
                           glm::vec4(SpectrumToColor(pb.spectrum) * 0.55f, 8.0f), pb.width * 0.35f);
            }
        }

        if (!verts.empty()) {
            size_t count = std::min<size_t>(verts.size(), 6144);
            beamVbo_.SubData(0, count * sizeof(BeamVertex), verts.data());
            glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glDepthMask(GL_FALSE);
            glUseProgram(progBeam);
            glBindVertexArray(beamVao_.Id());
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(count));
        }
    }

    // 4. Additive Sparks & Shockwave Rings (with explicit GL state + radial soft-glow UVs!)
    if (!particles_.empty()) {
        if (GLuint progPart = shaders.Get("helio_particles")) {
            std::vector<ParticleVertex> pVerts;
            pVerts.reserve(particles_.size() * 6);
            glm::vec3 camR = camera.Right();
            glm::vec3 camU = camera.Up();
            for (const auto& p : particles_) {
                float u = std::clamp(p.age / std::max(p.life, 0.01f), 0.0f, 1.0f);
                float alpha = 1.0f - u;
                if (p.kind == 1) {
                    float r = p.size * (0.25f + u * 1.15f);
                    for (int s = 0; s < 12; ++s) {
                        float a0 = static_cast<float>(s) * (2.0f * kPi / 12.0f);
                        float a1 = static_cast<float>(s + 1) * (2.0f * kPi / 12.0f);
                        glm::vec3 i0(p.pos.x + std::cos(a0) * (r * 0.78f), 0.25f, p.pos.z + std::sin(a0) * (r * 0.78f));
                        glm::vec3 o0(p.pos.x + std::cos(a0) * r, 0.25f, p.pos.z + std::sin(a0) * r);
                        glm::vec3 o1(p.pos.x + std::cos(a1) * r, 0.25f, p.pos.z + std::sin(a1) * r);
                        glm::vec3 i1(p.pos.x + std::cos(a1) * (r * 0.78f), 0.25f, p.pos.z + std::sin(a1) * (r * 0.78f));
                        glm::vec4 cs(p.color, alpha);
                        pVerts.push_back({i0, cs, {0.0f, 0.0f}}); pVerts.push_back({o0, cs, {0.0f, 0.55f}}); pVerts.push_back({o1, cs, {0.0f, 0.55f}});
                        pVerts.push_back({i0, cs, {0.0f, 0.0f}}); pVerts.push_back({o1, cs, {0.0f, 0.55f}}); pVerts.push_back({i1, cs, {0.0f, 0.0f}});
                    }
                } else {
                    float sz = p.size * (0.4f + 0.6f * alpha);
                    glm::vec3 r = camR * sz;
                    glm::vec3 uVec = camU * sz;
                    glm::vec4 cs(p.color, alpha);
                    pVerts.push_back({p.pos - r - uVec, cs, {-1.0f, -1.0f}});
                    pVerts.push_back({p.pos + r - uVec, cs, { 1.0f, -1.0f}});
                    pVerts.push_back({p.pos + r + uVec, cs, { 1.0f,  1.0f}});
                    pVerts.push_back({p.pos - r - uVec, cs, {-1.0f, -1.0f}});
                    pVerts.push_back({p.pos + r + uVec, cs, { 1.0f,  1.0f}});
                    pVerts.push_back({p.pos - r + uVec, cs, {-1.0f,  1.0f}});
                }
            }
            if (!pVerts.empty()) {
                size_t cnt = std::min<size_t>(pVerts.size(), 24000);
                particleVbo_.SubData(0, cnt * sizeof(ParticleVertex), pVerts.data());
                glDisable(GL_CULL_FACE);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                glDepthMask(GL_FALSE);
                glUseProgram(progPart);
                glBindVertexArray(particleVao_.Id());
                glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(cnt));
            }
        }
    }
    if (profiler) profiler->EndPass();

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);

    // 5. Shared Jimenez 6-Mip Bloom + AgX HDR Tonemapping (ensure PostFx matches viewport & restore uboPostFx_!)
    if (profiler) profiler->BeginPass("Helio_PostFX");
    postFx.Resize(width_, height_);
    if (config.enableBloom) {
        postFx.ExecuteBloom(hdrColor_.Id(), fullscreenVao_.Id(), uboPostFx_, shaders);
        uboPostFx_.SubData(0, sizeof(pfxUbo), &pfxUbo);
        glBindBufferBase(GL_UNIFORM_BUFFER, rhi::kUboPostFx, uboPostFx_.Id());
    }
    glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo_.Id());
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    if (GLuint progTone = shaders.Get("helio_tonemap")) {
        glUseProgram(progTone);
        glBindTextureUnit(rhi::kTexHdrColor, hdrColor_.Id());
        glBindTextureUnit(rhi::kTexBloom, postFx.BloomTextureId());
        glBindVertexArray(fullscreenVao_.Id());
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDepthMask(GL_TRUE);
    if (profiler) profiler->EndPass();
}

void HelioclastRenderer::BlitLdrToSwapchain(int swapWidth, int swapHeight) const noexcept {
    if (!initialized_) return;
    glBlitNamedFramebuffer(
        ldrFbo_.Id(), 0,
        0, 0, width_, height_,
        0, 0, swapWidth, swapHeight,
        GL_COLOR_BUFFER_BIT, GL_LINEAR);
}

} // namespace primordia::helioclast
