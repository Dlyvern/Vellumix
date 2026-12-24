#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"
#include "octahedral.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint source;
    float size;
} pc;

void main()
{
    vec2 uv = octahedralWrap((gl_FragCoord.xy - 1.0) / pc.size);
    float sourceSize = pc.size * 2.0;

    outColor = textureLod(sampler2D(textures[pc.source], samplers[k_samplerLinearClamp]), (uv * sourceSize + 1.0) / (sourceSize + 2.0), 0.0);
}
