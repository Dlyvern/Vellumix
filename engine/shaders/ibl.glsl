#ifndef VLX_IBL_GLSL
#define VLX_IBL_GLSL

#include "bindless.glsl"
#include "octahedral.glsl"

const vec2 k_iblAtlasSize = vec2(196.0, 130.0);
const uint k_iblLevelCount = 5u;
const uint k_iblIrradianceRect = 5u;
const uint k_iblRectCount = 6u;
const float k_iblBaseSize = 128.0;

const ivec3 k_iblRects[6] = ivec3[6](
    ivec3(0, 0, 128),
    ivec3(130, 0, 64),
    ivec3(130, 66, 32),
    ivec3(130, 100, 16),
    ivec3(148, 100, 8),
    ivec3(164, 66, 16));

vec3 sampleIblRect(uint texture, uint rect, vec3 direction)
{
    ivec3 area = k_iblRects[rect];
    vec2 uv = (vec2(area.xy) + 1.0 + octahedralEncode(direction) * float(area.z)) / k_iblAtlasSize;

    return textureLod(sampler2D(textures[texture], samplers[k_samplerLinearClamp]), uv, 0.0).rgb;
}

vec3 sampleSkyIrradiance(uint texture, vec3 normal)
{
    return sampleIblRect(texture, k_iblIrradianceRect, normal);
}

vec3 sampleSkyRadiance(uint texture, vec3 direction, float roughness)
{
    float level = clamp(roughness, 0.0, 1.0) * float(k_iblLevelCount - 1u);
    uint lower = min(uint(level), k_iblLevelCount - 1u);
    uint upper = min(lower + 1u, k_iblLevelCount - 1u);

    return mix(sampleIblRect(texture, lower, direction), sampleIblRect(texture, upper, direction), level - float(lower));
}

#endif
