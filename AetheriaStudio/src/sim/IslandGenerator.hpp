#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace primordia::sim {

enum class IslandArchetype : uint8_t {
    VolcanicCove         = 0, // Classic stratovolcano + sandy bay + 1 village + 2 totems
    AtollLagoon          = 1, // Turquoise coral ring + central lagoon + 3 islets (build sandbridges!)
    TwinCalderas         = 2, // Dual active volcanoes + 2 villages + central valley
    CanyonWaterfalls     = 3, // High basalt plateau + Stone Spring Shrine waterfalls + 2 villages
    ShatteredArchipelago = 4, // 4 sea-stack islands across tidal channels + 2 villages + 3 totems
    CraterCitadel        = 5  // Giant drowned caldera rim + central magma island + 3 villages + 3 totems
};

inline IslandArchetype ParseArchetype(std::string_view s) noexcept {
    if (s == "atoll" || s == "atoll_lagoon") return IslandArchetype::AtollLagoon;
    if (s == "twin" || s == "twin_calderas") return IslandArchetype::TwinCalderas;
    if (s == "canyon" || s == "canyon_waterfalls") return IslandArchetype::CanyonWaterfalls;
    if (s == "shattered" || s == "shattered_archipelago") return IslandArchetype::ShatteredArchipelago;
    if (s == "citadel" || s == "crater_citadel") return IslandArchetype::CraterCitadel;
    return IslandArchetype::VolcanicCove;
}

inline const char* ArchetypeName(IslandArchetype a) noexcept {
    switch (a) {
        case IslandArchetype::AtollLagoon:          return "Atoll Lagoon";
        case IslandArchetype::TwinCalderas:         return "Twin Calderas";
        case IslandArchetype::CanyonWaterfalls:     return "Canyon Waterfalls";
        case IslandArchetype::ShatteredArchipelago: return "Shattered Archipelago";
        case IslandArchetype::CraterCitadel:        return "Crater Citadel";
        default:                                    return "Volcanic Cove";
    }
}

inline const char* ArchetypeShortTag(IslandArchetype a) noexcept {
    switch (a) {
        case IslandArchetype::AtollLagoon:          return "ATOLL";
        case IslandArchetype::TwinCalderas:         return "TWIN VOLCANO";
        case IslandArchetype::CanyonWaterfalls:     return "WATERFALLS";
        case IslandArchetype::ShatteredArchipelago: return "ARCHIPELAGO";
        case IslandArchetype::CraterCitadel:        return "CITADEL";
        default:                                    return "COVE";
    }
}

struct IslandParams {
    int gridResolution = 512;     // 512x512 GPU simulation & heightfield resolution
    float worldSize = 768.0f;     // [-384, +384] meters — massive open-world continent & ocean
    float maxElevation = 94.0f;   // towering volcanic mountain peaks
    float seabedDepth = -16.0f;   // deep ocean floor around edges
    float seaLevel = 0.0f;
    uint64_t seed = 42;
    IslandArchetype archetype = IslandArchetype::VolcanicCove;
};

struct FoliagePlacement {
    glm::vec3 position{0.0f};
    float yawRad = 0.0f;
    float scale = 1.0f;
    uint32_t kind = 0; // 0 = palm tree, 1 = tropical bush, 2 = basalt boulder
};

struct VillageSite {
    glm::vec3 center{0.0f};
    glm::vec3 pierPos{0.0f};
    float pierYawRad = 0.0f;
    std::string name;
};

struct TotemSite {
    glm::vec3 pos{0.0f};
    int powerSlot = 0;          // 0=Petrify, 1=Rain, 2=Uplift, 3=Jellify, 4=Meteor
    glm::vec3 color{0.25f, 0.85f, 1.0f};
    std::string name;
};

struct NaturePodSite {
    glm::vec3 pos{0.0f};
    uint32_t kind = 0;          // 0 = Hydro-Pod (water burst), 1 = Ember-Pod (fire burst)
};

struct IslandStats {
    float minHeight = 0.0f;
    float maxHeight = 0.0f;
    float meanHeight = 0.0f;
    float edgeMaxHeight = 0.0f;
    float landFraction = 0.0f;
    float villageSlopeMax = 0.0f;
    float totemSlopeMax = 0.0f;
    uint32_t nanCount = 0;
    uint64_t deterministicHash = 0;
    glm::vec3 calderaCenter{0.0f};
    float calderaRadius = 0.0f;
    glm::vec3 breachSpot{0.0f};
    glm::vec3 calderaCenterB{0.0f};
    float calderaRadiusB = 0.0f;
    glm::vec3 breachSpotB{0.0f};
    bool hasSecondVolcano = false;
    bool hasSpringShrine = false;
    glm::vec3 villageSpot{0.0f};
    glm::vec3 pierSpot{0.0f};
    float pierYawRad = 0.0f;
    glm::vec3 totemSpot{0.0f};
    glm::vec3 springSpot{0.0f};
    glm::vec3 basinSpot{0.0f};
    glm::vec3 passageSpot{0.0f};
    std::vector<VillageSite> villages;
    std::vector<TotemSite> totems;
    std::vector<NaturePodSite> naturePods;
};

struct IslandHeightfield {
    IslandParams params;
    std::vector<float> bedrock;       // solid volcanic bedrock elevation (size = res * res)
    std::vector<float> sand;          // mobile golden sand & soil thickness >= 0 (size = res * res)
    std::vector<float> heights;       // total initial surface = bedrock + sand
    std::vector<float> craterGlow;    // [0, 1] inside caldera magma pit
    std::vector<float> vegInit;       // [0, 1] initial tropical meadow/foliage density
    std::vector<float> riverMask;     // [0, 1] carved valley channel
    std::vector<glm::vec3> normals;   // surface normals
    std::vector<FoliagePlacement> foliage;
    IslandStats stats;

    float SampleHeight(float worldX, float worldZ) const noexcept;
    glm::vec3 SampleNormal(float worldX, float worldZ) const noexcept;
};

IslandHeightfield GenerateVolcanicIsland(const IslandParams& params);

} // namespace primordia::sim
