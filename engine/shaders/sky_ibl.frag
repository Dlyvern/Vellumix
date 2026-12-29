#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "constants.glsl"
#include "ibl.glsl"
#include "ibl_filter.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint environment[5];
} pc;

const uint k_sampleCount = 48u;
const int k_irradianceLevel = 2;
const float k_maxLuminance = 60000.0;

vec3 sampleEnvironment(uint level, vec3 direction)
{
    float size = k_iblBaseSize / float(1u << level);
    vec2 uv = (octahedralEncode(direction) * size + 1.0) / (size + 2.0);

    return textureLod(sampler2D(textures[nonuniformEXT(pc.environment[level])], samplers[k_samplerLinearClamp]), uv, 0.0).rgb;
}

vec3 sampleEnvironment(float level, vec3 direction)
{
    level = clamp(level, 0.0, float(k_iblLevelCount - 1u));

    uint lower = uint(level);
    uint upper = min(lower + 1u, k_iblLevelCount - 1u);

    return mix(sampleEnvironment(lower, direction), sampleEnvironment(upper, direction), level - float(lower));
}

vec3 prefilter(vec3 n, float roughness)
{
    float alpha = roughness * roughness;
    float alpha2 = alpha * alpha;
    float texelSolidAngle = 4.0 * k_pi / (k_iblBaseSize * k_iblBaseSize);
    mat3 frame = tangentFrame(n);

    vec3 sum = vec3(0.0);
    float weight = 0.0;

    for(uint i = 0u; i < k_sampleCount; ++i)
    {
        vec3 local = sampleGgx(hammersley(i, k_sampleCount), alpha2);
        vec3 h = frame * local;
        vec3 l = 2.0 * dot(n, h) * h - n;
        float NdotL = dot(n, l);

        if(NdotL <= 0.0)
            continue;

        float d = local.z * local.z * (alpha2 - 1.0) + 1.0;
        float pdf = alpha2 / (k_pi * d * d) * 0.25;
        float sampleSolidAngle = 1.0 / (float(k_sampleCount) * max(pdf, 1e-6));
        float level = 0.5 * log2(sampleSolidAngle / texelSolidAngle) + 1.0;

        sum += sampleEnvironment(level, l) * NdotL;
        weight += NdotL;
    }

    return sum / max(weight, 1e-4);
}

vec3 irradiance(vec3 n)
{
    int size = int(k_iblBaseSize) >> k_irradianceLevel;
    vec3 sum = vec3(0.0);
    float weight = 0.0;

    for(int y = 0; y < size; ++y)
    {
        for(int x = 0; x < size; ++x)
        {
            vec2 uv = (vec2(x, y) + 0.5) / float(size);
            float cosine = max(dot(n, octahedralDecode(uv)), 0.0) * octahedralSolidAngleWeight(uv);

            sum += texelFetch(sampler2D(textures[pc.environment[k_irradianceLevel]], samplers[k_samplerNearestClamp]), ivec2(x, y) + 1, 0).rgb * cosine;
            weight += cosine;
        }
    }

    return sum * k_pi / max(weight, 1e-4);
}

void main()
{
    IblTexel texel = findIblTexel(ivec2(gl_FragCoord.xy));
    vec3 result = vec3(0.0);

    if(texel.rect == k_iblIrradianceRect)
        result = irradiance(texel.direction);
    else if(texel.rect == 0u)
        result = sampleEnvironment(0u, texel.direction);
    else if(texel.rect < k_iblLevelCount)
        result = prefilter(texel.direction, iblRoughness(texel.rect));

    outColor = vec4(clamp(result, vec3(0.0), vec3(k_maxLuminance)), 1.0);
}
