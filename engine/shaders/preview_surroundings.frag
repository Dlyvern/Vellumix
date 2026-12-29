#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "ibl_filter.glsl"
#include "preview_studio.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec3 lightDirection;
    float sunIlluminance;
} pc;

const uint k_sampleCount = 1024u;
const int k_irradianceSize = 32;

vec3 prefilter(vec3 n, float roughness)
{
    float alpha = roughness * roughness;
    mat3 frame = tangentFrame(n);
    vec3 sum = vec3(0.0);
    float weight = 0.0;

    for(uint i = 0u; i < k_sampleCount; ++i)
    {
        vec3 h = frame * sampleGgx(hammersley(i, k_sampleCount), alpha * alpha);
        vec3 l = 2.0 * dot(n, h) * h - n;
        float NdotL = dot(n, l);

        if(NdotL <= 0.0)
            continue;

        sum += studioRadiance(l, pc.lightDirection, pc.sunIlluminance) * NdotL;
        weight += NdotL;
    }

    return sum / max(weight, 1e-4);
}

vec3 irradiance(vec3 n)
{
    vec3 sum = vec3(0.0);
    float weight = 0.0;

    for(int y = 0; y < k_irradianceSize; ++y)
    {
        for(int x = 0; x < k_irradianceSize; ++x)
        {
            vec2 uv = (vec2(x, y) + 0.5) / float(k_irradianceSize);
            vec3 direction = octahedralDecode(uv);
            float cosine = max(dot(n, direction), 0.0) * octahedralSolidAngleWeight(uv);

            sum += studioRadiance(direction, pc.lightDirection, pc.sunIlluminance) * cosine;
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
        result = studioRadiance(texel.direction, pc.lightDirection, pc.sunIlluminance);
    else if(texel.rect < k_iblLevelCount)
        result = prefilter(texel.direction, iblRoughness(texel.rect));

    outColor = vec4(result, 1.0);
}
