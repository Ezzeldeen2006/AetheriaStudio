// Single-source-of-truth OpenGL 4.6 binding slots (mirrored 1:1 in src/rhi/Bindings.hpp)
#define UBO_CAMERA       0
#define UBO_LIGHTING     1
#define UBO_OBJECT       2
#define UBO_POSTFX       3
#define UBO_FLUID_SIM    4
#define UBO_BRUSH        5

#define SSBO_SIM_METRICS     0
#define SSBO_INSTANCES       1
#define SSBO_VISIBLE_INDICES 2
#define SSBO_DRAW_CMDS       3
#define SSBO_PARTICLES       4
#define SSBO_PARTICLE_META   5
#define SSBO_PROBES          6
#define SSBO_ANIM_AGENTS     7
#define SSBO_HELIO_BEAMS     8

#define TEX_G_ALBEDO        0
#define TEX_G_NORMAL        1
#define TEX_G_EMISSIVE      2
#define TEX_G_ENTITY_ID     3
#define TEX_G_DEPTH         4
#define TEX_CSM_ARRAY       5
#define TEX_HDR_COLOR       6
#define TEX_LDR_COLOR       7
#define TEX_BEDROCK_H       8
#define TEX_SAND_H          9
#define TEX_OBSIDIAN        10
#define TEX_WATER_H         11
#define TEX_WATER_FLUX      12
#define TEX_WATER_VEL       13
#define TEX_LAVA_HT         14
#define TEX_LAVA_FLUX       15
#define TEX_LAVA_VEL        16
#define TEX_VEG_FIRE_WET    17
#define TEX_IRRADIANCE_CUBE 18
#define TEX_PREFILTER_CUBE  19
#define TEX_BRDF_LUT        20
#define TEX_GTAO            21
#define TEX_BLOOM           22
#define TEX_SCENE_COPY      23
#define TEX_VOLUMETRIC      24
#define TEX_MINIMAP         25

#define IMG_SLOT0 0
#define IMG_SLOT1 1
#define IMG_SLOT2 2
#define IMG_SLOT3 3
#define IMG_SLOT4 4
#define IMG_SLOT5 5
#define IMG_SLOT6 6
#define IMG_SLOT7 7

#define CSM_CASCADE_COUNT 4
#define MAX_PARTICLES     32768u
