#ifndef VLX_CUTOUT_GLSL
#define VLX_CUTOUT_GLSL

#include "bindless.glsl"
#include "material_data.glsl"

bool isCutOut(MaterialData material, vec2 uv)
{
    float alpha = material.baseColorFactor.a;

    if(material.baseColorTexture != k_noTexture)
        alpha *= texture(sampler2D(textures[nonuniformEXT(material.baseColorTexture)], samplers[k_samplerLinearRepeat]), uv).a;

    return alpha < material.alphaCutoff;
}

#endif
