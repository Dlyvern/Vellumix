#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(push_constant) uniform PushConstants
{
    uint depthTexture;
} pc;

void main()
{
    gl_FragDepth = texelFetch(sampler2D(textures[pc.depthTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).r;
}
