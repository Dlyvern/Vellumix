#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint inputTexture;
    uint curve;
    uint writeLuma;
} pc;

const uint k_curveAgX = 0u;
const uint k_curvePbrNeutral = 1u;

vec3 agxContrast(vec3 x)
{
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;

    return 15.5 * x4 * x2
         - 40.14 * x4 * x
         + 31.96 * x4
         - 6.868 * x2 * x
         + 0.4298 * x2
         + 0.1191 * x
         - 0.00232;
}

vec3 agx(vec3 color)
{
    const mat3 inset = mat3(
        0.842479062253094, 0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772, 0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104);

    const mat3 outset = mat3(
        1.19687900512017, -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433, 1.15107367264116);

    const float minEv = -12.47393;
    const float maxEv = 4.026069;

    color = inset * max(color, vec3(1e-10));
    color = clamp(log2(color), minEv, maxEv);
    color = (color - minEv) / (maxEv - minEv);
    color = agxContrast(color);
    color = outset * color;

    return pow(max(color, vec3(0.0)), vec3(2.2));
}

vec3 pbrNeutral(vec3 color)
{
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;

    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    color -= offset;

    float peak = max(color.r, max(color.g, color.b));

    if(peak < startCompression)
        return color;

    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    color *= newPeak / peak;

    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return mix(color, vec3(newPeak), g);
}

float linearToSrgb(float value)
{
    return value <= 0.0031308 ? value * 12.92 : 1.055 * pow(value, 1.0 / 2.4) - 0.055;
}

float srgbToLinear(float value)
{
    return value <= 0.04045 ? value / 12.92 : pow((value + 0.055) / 1.055, 2.4);
}

float hashNoise(uvec2 pixel, uint seed)
{
    uint state = pixel.x * 1664525u + pixel.y * 1013904223u + seed * 374761393u;
    state = (state ^ (state >> 15u)) * 2246822519u;
    state = (state ^ (state >> 13u)) * 3266489917u;
    state ^= state >> 16u;

    return float(state) * (1.0 / 4294967296.0);
}

vec3 dither(vec3 color)
{
    uvec2 pixel = uvec2(gl_FragCoord.xy);
    vec3 noise = vec3(hashNoise(pixel, 0u), hashNoise(pixel, 1u), hashNoise(pixel, 2u)) + vec3(hashNoise(pixel, 3u), hashNoise(pixel, 4u), hashNoise(pixel, 5u)) - 1.0;
    vec3 encoded = vec3(linearToSrgb(color.r), linearToSrgb(color.g), linearToSrgb(color.b)) + noise / 255.0;

    encoded = clamp(encoded, 0.0, 1.0);

    return vec3(srgbToLinear(encoded.r), srgbToLinear(encoded.g), srgbToLinear(encoded.b));
}

void main()
{
    vec3 hdr = texelFetch(sampler2D(textures[pc.inputTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).rgb;
    vec3 mapped;

    if(pc.curve == k_curveAgX)
        mapped = agx(hdr);
    else if(pc.curve == k_curvePbrNeutral)
        mapped = pbrNeutral(hdr);
    else
        mapped = hdr;

    mapped = clamp(mapped, 0.0, 1.0);

    float alpha = pc.writeLuma != 0u ? linearToSrgb(dot(mapped, vec3(0.2126, 0.7152, 0.0722))) : 1.0;
    outColor = vec4(dither(mapped), alpha);
}
