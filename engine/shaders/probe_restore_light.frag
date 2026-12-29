#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "octahedral.glsl"
#include "probe_fill.glsl"
#include "probe_light.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out vec4 outLight;
layout(location = 1) out vec4 outSkyVisibility;

void main()
{
    ProbePictures light = pc.tiles.items[inItem].light;

    ivec2 local = ivec2(gl_FragCoord.xy) - inOrigin;
    uint side = pc.tileSize.x - 2u;
    vec2 place = octahedralWrap((vec2(local) - 0.5) / float(side));
    uvec2 texel = min(uvec2(place * float(side)), uvec2(side - 1u));
    uint index = texel.y * side + texel.x;

    bool isSharp = side == k_sharpSide;
    uint lightStart = isSharp ? k_sharpStart : 0u;
    uint skyStart = isSharp ? k_sharpSkyStart : k_softSkyStart;

    outLight = vec4(unpackLight(light.words[lightStart + index]), 1.0);
    outSkyVisibility = vec4(unpackUnorm4x8(light.words[skyStart + index / 4u])[index % 4u], 0.0, 0.0, 1.0);
}
