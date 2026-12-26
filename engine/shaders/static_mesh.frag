#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "static_mesh.glsl"

layout(location = 0) out vec4 outColor;

void main()
{
    outColor = vec4(shadeMesh().color, 1.0);
}
