#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"
#include "material_data.glsl"

layout(location = 0) in vec2 inUv;
layout(location = 3) flat in uint inMaterialIndex;

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
} pc;

void main()
{
    MaterialData material = pc.materials.items[inMaterialIndex];

    float alpha = material.baseColorFactor.a;

    if(material.baseColorTexture != k_noTexture)
        alpha *= texture(sampler2D(textures[nonuniformEXT(material.baseColorTexture)], samplers[k_samplerLinearRepeat]), inUv).a;

    if(alpha < material.alphaCutoff)
        discard;
}
