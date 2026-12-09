// Analytical AgX tone mapping (Troy Sobotka / minimalist GLSL) + Punchy look + sRGB transfer
// Note: AgxTonemapSrgb() returns display-ready sRGB values directly (do NOT double-encode!).

vec3 AgxDefaultContrastApprox(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return + 15.5     * x4 * x2
           - 40.14    * x4 * x
           + 31.96    * x4
           - 6.868    * x2 * x
           + 0.4298   * x2
           + 0.1191   * x
           - 0.00232;
}

vec3 AgxPunchyLook(vec3 val) {
    const vec3 lw = vec3(0.2126, 0.7152, 0.0722);
    vec3 offset = vec3(0.0);
    vec3 slope  = vec3(1.0);
    vec3 power  = vec3(1.18);
    float sat   = 1.24;

    val = pow(max(val * slope + offset, vec3(1e-6)), power);
    float luma = dot(val, lw);
    return clamp(luma + sat * (val - luma), 0.0, 1.0);
}

// Input: linear HDR radiance. Output: display-encoded sRGB [0, 1].
vec3 AgxTonemapSrgb(vec3 val) {
    const mat3 agxMat = mat3(
        0.842479062253094,  0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772,  0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104
    );
    const mat3 agxMatInv = mat3(
         1.19687900512017,   -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368,  1.15190312990417,   -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433,  1.15107367264116
    );
    const float minEv = -12.47393;
    const float maxEv = 4.026069;

    val = max(val, vec3(1e-6));
    val = agxMat * val;
    val = clamp(log2(val), minEv, maxEv);
    val = (val - minEv) / (maxEv - minEv);
    val = AgxDefaultContrastApprox(val);
    val = clamp(agxMatInv * val, 0.0, 1.0);
    return AgxPunchyLook(val);
}

vec3 LinearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}
