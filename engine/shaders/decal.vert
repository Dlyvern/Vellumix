#version 460

#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "decal_data.glsl"

layout(location = 0) flat out uint outDecal;

void main()
{
    vec3 corner = vec3(gl_VertexIndex & 1, (gl_VertexIndex >> 1) & 1, (gl_VertexIndex >> 2) & 1) - 0.5;

    outDecal = gl_InstanceIndex;
    gl_Position = pc.view.decals.items[gl_InstanceIndex].boxToClip * vec4(corner, 1.0);
}
