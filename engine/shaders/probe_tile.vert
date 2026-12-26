#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "probe_fill.glsl"

layout(location = 0) flat out uint outItem;
layout(location = 1) flat out ivec2 outOrigin;

const vec2 k_corners[6] = vec2[6](
    vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
    vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0));

void main()
{
    uint item = uint(gl_VertexIndex) / 6u;
    uint index = pc.targetBySlot != 0u ? pc.tiles.items[item].slot : item;
    uvec2 origin = uvec2(index % pc.targetColumns, index / pc.targetColumns) * pc.tileSize;
    vec2 position = (vec2(origin) + k_corners[gl_VertexIndex % 6] * vec2(pc.tileSize)) / vec2(pc.targetSize);

    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
    outItem = item;
    outOrigin = ivec2(origin);
}
