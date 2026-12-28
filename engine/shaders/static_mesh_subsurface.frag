#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "static_mesh_surface.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outNormal;
layout(location = 2) out vec4 outMirror;
layout(location = 3) out vec4 outDiffuse;
layout(location = 4) out vec2 outSmoothNormal;
layout(location = 5) out vec4 outSubsurface;

void main()
{
    MeshPixel pixel = shadeMeshSurface();

    outColor = vec4(pixel.color, 1.0);
    outNormal = pixel.normal;
    outMirror = pixel.mirror;
    outDiffuse = pixel.diffuse;
    outSmoothNormal = pixel.smoothNormal;
    outSubsurface = vec4(pixel.subsurface, 0.0);
}
