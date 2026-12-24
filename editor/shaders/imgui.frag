#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec4 inColor;

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec2 scale;
    vec2 translate;
    uint textureIndex;
} pc;

vec3 srgbToLinear(vec3 color)
{
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), color));
}

void main()
{
    vec4 color = vec4(srgbToLinear(inColor.rgb), inColor.a);
    outColor = color * texture(sampler2D(textures[nonuniformEXT(pc.textureIndex)], samplers[k_samplerLinearRepeat]), inUv);
}
