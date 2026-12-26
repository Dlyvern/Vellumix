#version 450

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint motionTexture;
} pc;

void main()
{
    vec2 motion = texelFetch(textures[pc.motionTexture], ivec2(gl_FragCoord.xy), 0).rg;

    outColor = vec4(abs(motion) * 50.0, 0.0, 1.0);
}
