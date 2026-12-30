#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_GOOGLE_include_directive : require

#include "background_blur.glsl"
#include "static_mesh.glsl"

layout(location = 0) out vec4 outScatter;

void main()
{
    outScatter = vec4(packScatter(loadMeshSurface().surface.roughness, 1.0 / gl_FragCoord.w), packDrawOrder(pc.drawOrder));
}
