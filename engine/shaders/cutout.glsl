#ifndef VLX_CUTOUT_GLSL
#define VLX_CUTOUT_GLSL

#include "material_data.glsl"
#include "tiled_texture.glsl"

bool isCutOut(MaterialData material, vec2 uv)
{
    float alpha = material.baseColorFactor.a;

    if(material.baseColorTexture != k_noTexture)
        alpha *= sampleTiled(material.baseColorTexture, uv * material.repeat).a;

    return alpha < material.alphaCutoff;
}

#endif
