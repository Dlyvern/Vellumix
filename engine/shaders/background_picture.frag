#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outPicture;

layout(push_constant) uniform PushConstants
{
    uint colorTexture;
} pc;

const float k_maxColor = 65000.0;

void main()
{
    vec3 color = texelFetch(sampler2D(textures[pc.colorTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).rgb;
    outPicture = vec4(clamp(color, vec3(0.0), vec3(k_maxColor)), 1.0);
}
