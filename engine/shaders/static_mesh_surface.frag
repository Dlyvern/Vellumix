#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "static_mesh.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outNormal;
layout(location = 2) out vec4 outMirror;
layout(location = 3) out vec3 outSoftReflection;

void main()
{
    MeshPixel pixel = shadeMesh();

    outColor = vec4(pixel.color, 1.0);
    outNormal = pixel.normal;
    outMirror = pixel.mirror;
    outSoftReflection = pixel.softReflection;
}
