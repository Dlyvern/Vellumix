#version 460

#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "probe_ball.glsl"

layout(location = 0) flat out uint outSlot;
layout(location = 1) out vec2 outPosition;

const vec2 k_corners[6] = vec2[6](
    vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(-1.0, 1.0),
    vec2(-1.0, 1.0), vec2(1.0, -1.0), vec2(1.0, 1.0));

void main()
{
    int probe = gl_VertexIndex / 6;
    ivec3 count = pc.probes.grids[0].count;
    int gridSize = count.x * count.y * count.z;
    int index = probe % gridSize;

    ProbeGrid grid = pc.probes.grids[probe / gridSize];
    ivec3 slot = ivec3(index % count.x, (index / count.x) % count.y, index / (count.x * count.y));
    ivec3 offset = slot - grid.firstSlot;
    offset += count * ivec3(lessThan(offset, ivec3(0)));

    vec2 corner = k_corners[gl_VertexIndex % 6];
    vec3 center = (vec3(grid.firstCell + offset) + loadProbePlace(pc.probes, uint(probe)).offset) * grid.spacing;
    vec3 position = center + (pc.right * corner.x + pc.up * corner.y) * (pc.radius * grid.spacing);

    gl_Position = pc.viewProjection * vec4(position, 1.0);
    outSlot = uint(probe);
    outPosition = corner;
}
