#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "probe_fill.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out vec4 outAlbedo;
layout(location = 1) out vec2 outNormal;
layout(location = 2) out float outDistance;
layout(location = 3) out vec3 outEmissive;

vec3 srgbToLinear(vec3 color)
{
    vec3 low = color / 12.92;
    vec3 high = pow((color + 0.055) / 1.055, vec3(2.4));

    return mix(high, low, lessThanEqual(color, vec3(0.04045)));
}

vec3 unpackGlow(uint bits)
{
    uint red = (bits & 0x7FFu) << 4;
    uint green = ((bits >> 11) & 0x7FFu) << 4;
    uint blue = (bits >> 22) << 5;

    return vec3(unpackHalf2x16(red | (green << 16)), unpackHalf2x16(blue).x);
}

void main()
{
    ProbePictures pictures = pc.tiles.items[inItem].pictures;

    uvec2 local = uvec2(ivec2(gl_FragCoord.xy) - inOrigin);
    uint texels = pc.tileSize.x * pc.tileSize.y;
    uint texel = local.y * pc.tileSize.x + local.x;
    uint halfWord = (texel & 1u) * 16u;

    vec4 albedo = unpackUnorm4x8(pictures.words[texel]);
    uint normal = pictures.words[texels + texel / 2u] >> halfWord;
    uint reach = pictures.words[texels + (texels + texel) / 2u] >> halfWord;

    outAlbedo = vec4(srgbToLinear(albedo.rgb), albedo.a);
    outNormal = unpackUnorm4x8(normal).rg;
    outDistance = unpackHalf2x16(reach).x;
    outEmissive = pc.tiles.items[inItem].hasGlow != 0u ? unpackGlow(pictures.words[texels * 2u + texel]) : vec3(0.0);
}
