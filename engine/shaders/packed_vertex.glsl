#ifndef VLX_PACKED_VERTEX_GLSL
#define VLX_PACKED_VERTEX_GLSL

#include "octahedral.glsl"

vec3 getGridPosition(uvec3 positionAndNormal)
{
    return vec3(positionAndNormal & 0xFFFFFFu);
}

vec3 getPosition(uvec3 positionAndNormal, vec4 grid)
{
    return grid.xyz + getGridPosition(positionAndNormal) * grid.w;
}

vec3 getNormal(uvec3 positionAndNormal)
{
    uvec3 bytes = positionAndNormal >> 24;
    uint normal = bytes.x | bytes.y << 8 | bytes.z << 16;

    return octahedralDecode(vec2(normal & 0xFFFu, normal >> 12) / 4094.0);
}

#endif
