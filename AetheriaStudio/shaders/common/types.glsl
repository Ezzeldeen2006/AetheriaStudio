#include "common/bindings.glsl"

layout(std140, binding = UBO_CAMERA) uniform CameraBlock {
    mat4 uView;
    mat4 uProj;
    mat4 uViewProj;
    mat4 uInvViewProj;
    vec4 uCameraPosNear;     // xyz = camera world pos, w = nearPlane
    vec4 uViewportFarTime;   // xy = viewport size, z = farPlane, w = simTime
    vec4 uFrustumPlanes[6];
};

layout(std140, binding = UBO_LIGHTING) uniform LightingBlock {
    mat4 uLightSpaceMatrices[CSM_CASCADE_COUNT];
    vec4 uCascadeSplits;     // view-space far depth per cascade
    vec4 uSunDirIntensity;   // xyz = direction TO sun (normalized), w = intensity
    vec4 uSunColor;          // rgb = linear color, w = enableCSM
    vec4 uSkyZenith;         // rgb = sky zenith color, w = shadowBiasBase
    vec4 uSkyHorizon;        // rgb = sky horizon color, w = shadowSlopeBias
    vec4 uGroundAmbient;     // rgb = ground ambient bounce, w = seaLevel
    vec4 uFeatureFlags;      // x = enableIBL, y = enableGTAO, z = enableVolumetrics, w = qualityTier (0..3)
};

layout(std140, binding = UBO_OBJECT) uniform ObjectBlock {
    mat4 uModel;
    vec4 uBaseColorRough;    // rgb = linear albedo, w = roughness
    vec4 uEmissiveMetal;     // rgb = linear emissive, w = metallic
    uvec4 uEntityFlags;      // x = entityId, y = materialMode, z = extraFlags, w = subMeshTag
};

layout(std140, binding = UBO_POSTFX) uniform PostFxBlock {
    vec4 uPostParams;        // x = exposure, y = enableAgX, z = debugViewMode, w = csmSliceIndex
    vec4 uPostNearFarBloom;  // x = near, y = far, z = enableBloom, w = bloomMix
    vec4 uPostCinematicFx;   // x = visorOpen, y = glitchAmt, z = lightningFlash, w = boltAzimuth
};

layout(std140, binding = UBO_FLUID_SIM) uniform FluidSimBlock {
    vec4 uFluidGrid;         // x = gridRes, y = worldSize, z = cellSize, w = seaLevel
    vec4 uFluidPhys;         // x = subDt, y = gravity, z = pipeArea, w = fluxDamping
    vec4 uFluidSpring;       // xy = springWorldXZ, z = radius, w = rate (m/s)
    vec4 uFluidDrop;         // xy = dropWorldXZ, z = radius, w = addedHeight
    vec4 uFluidTsunami;      // x = edge, y = waveHeight, z = phase(0=off,1=drawback,2=surge), w = closedBasin
    vec4 uFluidTsunamiWave;  // x = progress[0..1], y = stillWaterFactor[0..1], z = rainRate, w = simTime
    vec4 uFluidVolcano;      // xy = calderaXZ, z = ventRadius, w = eruptionRate (m/s)
    vec4 uFluidLavaPhys;     // x = lavaPipeArea, y = eruptTempC, z = coolRateC/s, w = reactRate
    vec4 uFluidLavaDrop;     // xy = dropWorldXZ, z = radius, w = addedLavaHeight
    vec4 uFluidEmitters;     // xy = breachWorldXZ, zw = hearthWorldXZ
    vec4 uFluidVolcanoB;     // xy = caldera2XZ, z = radius2, w = eruptionRate2 (m/s)
    vec4 uFluidBreachB;      // xy = breach2XZ, zw = spring2XZ
    vec4 uVillageCenters[4]; // xy = villageXZ, z = active(1/0), w = reserved
};

layout(std140, binding = UBO_BRUSH) uniform BrushBlock {
    vec4 uBrushPosRad;       // xy = worldXZ, z = radius, w = mode
    vec4 uBrushMatAmt;       // x = material, y = rate, z = carriedTemp, w = dt
};
