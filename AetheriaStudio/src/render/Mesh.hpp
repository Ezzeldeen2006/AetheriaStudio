#pragma once

#include "rhi/GLHandles.hpp"
#include "sim/IslandGenerator.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <glm/glm.hpp>
#include <string_view>
#include <vector>

namespace primordia::render {

struct MeshVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec4 colorData{1.0f, 1.0f, 1.0f, 0.0f}; // rgb = linear tint, a = emissive boost (props) or crater/sway hint
};

struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t> indices;
};

class ProceduralMesh {
public:
    void Upload(std::string_view label, const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices);
    void Upload(std::string_view label, const MeshData& data) { Upload(label, data.vertices, data.indices); }
    void UpdateDynamic(std::string_view label, const MeshData& data);
    void Draw() const noexcept;
    void DrawInstanced(uint32_t instanceCount) const noexcept;
    void Reset() noexcept;

    uint32_t IndexCount() const noexcept { return indexCount_; }
    uint32_t VertexCount() const noexcept { return vertexCount_; }
    bool Valid() const noexcept { return vao_ && indexCount_ > 0; }

    // Blender / Wavefront .obj static asset loader (searches data/models/<filename>)
    static bool LoadObjData(
        const std::filesystem::path& filename,
        MeshData& out,
        const glm::vec3& tint = glm::vec3(1.0f),
        float colorDataA = 0.0f);

    // Terrain & Ocean grid builders
    static ProceduralMesh CreatePlane(std::string_view label, float size, int subdivisions, const glm::vec3& tint);
    static ProceduralMesh CreateOceanSkirt(std::string_view label, float innerSize, float outerSize);

    // High-craft architectural & gameplay meshes
    static MeshData BuildVillageHutData();
    static MeshData BuildVillagePlazaData();
    static MeshData BuildWoodenPierData();
    static MeshData BuildElementalTotemData(const glm::vec3& crystalColor);
    static MeshData BuildTotemAltarOnlyData();
    static MeshData BuildTotemCrystalData();
    static MeshData BuildTribalVillagerData();
    static MeshData BuildOutriggerCanoeData();
    static MeshData BuildSeabirdData();
    static MeshData BuildLightBeamCylinderData();
    static MeshData BuildPassagePortalData();
    static MeshData BuildNaturePodData(uint32_t kind);
    static MeshData BuildHorizonRingData(float innerRadius, float outerRadius);
    static MeshData BuildVortexFunnelData();
    static MeshData BuildSpiritRibbonData(const std::array<glm::vec3, 16>& pts, const glm::vec3& camPos, float baseHalfWidth = 0.65f);
    static MeshData BuildSphereData(float radius, int rings, int sectors, const glm::vec3& tint, float emissiveBoost = 0.0f);
    static MeshData BuildOctaCoreData();
    static MeshData BuildGyroRingCoreData();
    static MeshData BuildStarPrismCoreData();

    // High-craft tropical nature meshes for MDI GPU instancing
    static MeshData BuildPalmTreeData();
    static MeshData BuildTropicalBushData();
    static MeshData BuildBasaltRockData();

    static ProceduralMesh CreateVillageHut(std::string_view label);
    static ProceduralMesh CreateVillagePlaza(std::string_view label);
    static ProceduralMesh CreateWoodenPier(std::string_view label);
    static ProceduralMesh CreateElementalTotem(std::string_view label, const glm::vec3& crystalColor = glm::vec3(0.25f, 0.85f, 1.0f));
    static ProceduralMesh CreateTotemAltarOnly(std::string_view label);
    static ProceduralMesh CreateTotemCrystal(std::string_view label);
    static ProceduralMesh CreateTribalVillager(std::string_view label);
    static ProceduralMesh CreateOutriggerCanoe(std::string_view label);
    static ProceduralMesh CreateSeabird(std::string_view label);
    static ProceduralMesh CreateLightBeamCylinder(std::string_view label);
    static ProceduralMesh CreatePassagePortal(std::string_view label);
    static ProceduralMesh CreateNaturePod(std::string_view label, uint32_t kind);
    static ProceduralMesh CreateHorizonRing(std::string_view label, float innerRadius = 600.0f, float outerRadius = 1550.0f);
    static ProceduralMesh CreateVortexFunnel(std::string_view label);
    static ProceduralMesh CreateSphere(std::string_view label, float radius, int rings, int sectors, const glm::vec3& tint, float emissiveBoost = 0.0f);
    static ProceduralMesh CreateOctaCore(std::string_view label);
    static ProceduralMesh CreateGyroRingCore(std::string_view label);
    static ProceduralMesh CreateStarPrismCore(std::string_view label);

private:
    rhi::VertexArray vao_;
    rhi::Buffer vbo_;
    rhi::Buffer ibo_;
    uint32_t vertexCount_ = 0;
    uint32_t indexCount_ = 0;
    bool dynamicVbo_ = false;
};

} // namespace primordia::render
