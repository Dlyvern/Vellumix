#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "reflection_data.glsl"

layout(location = 0) out vec2 outSolid;

layout(push_constant) uniform PushConstants
{
    ReflectionData reflection;
    uint level;
} pc;

vec2 loadFiner(ivec2 texel)
{
    uint finer = pc.level - 1u;
    return loadSolid(pc.reflection, finer, min(texel, levelSize(pc.reflection, finer) - 1));
}

void main()
{
    ivec2 first = ivec2(gl_FragCoord.xy) * 2;
    vec2 a = loadFiner(first);
    vec2 b = loadFiner(first + ivec2(1, 0));
    vec2 c = loadFiner(first + ivec2(0, 1));
    vec2 d = loadFiner(first + ivec2(1, 1));

    outSolid = vec2(min(min(a.x, b.x), min(c.x, d.x)), max(max(a.y, b.y), max(c.y, d.y)));
}
