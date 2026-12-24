#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

layout(constant_id = 0) const bool k_alphaMask = false;

#include "bindless.glsl"

layout(location = 0) in vec2 inUv;
layout(location = 0) out uint outEntity;

layout(push_constant) uniform PushConstants
{
    mat4 modelViewProjection;
    uint baseColorTexture;
    float alphaCutoff;
    uint entityValue;
} pc;

void main()
{
    if(k_alphaMask && pc.baseColorTexture != k_noTexture && texture(sampler2D(textures[pc.baseColorTexture], samplers[k_samplerLinearRepeat]), inUv).a < pc.alphaCutoff)
        discard;

    outEntity = pc.entityValue;
}
