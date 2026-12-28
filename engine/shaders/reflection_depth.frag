#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "screen_rays.glsl"

layout(location = 0) out vec2 outSolid;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
    uint level;
} pc;

vec2 loadFiner(SolidDepth solid, ivec2 texel)
{
    uint finer = pc.level - 1u;
    return loadSolid(pc.rays, solid, finer, min(texel, levelSize(pc.rays, finer) - 1));
}

void main()
{
    ivec2 first = ivec2(gl_FragCoord.xy) * 2;
    SolidDepth solid = makeSolidDepth(pc.rays);
    vec2 a = loadFiner(solid, first);
    vec2 b = loadFiner(solid, first + ivec2(1, 0));
    vec2 c = loadFiner(solid, first + ivec2(0, 1));
    vec2 d = loadFiner(solid, first + ivec2(1, 1));

    outSolid = vec2(min(min(a.x, b.x), min(c.x, d.x)), max(max(a.y, b.y), max(c.y, d.y)));
}
