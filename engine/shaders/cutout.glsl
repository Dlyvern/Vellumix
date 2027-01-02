#ifndef VLX_CUTOUT_GLSL
#define VLX_CUTOUT_GLSL

#include "material_data.glsl"
#include "tiled_texture.glsl"

float findHoleValue(MaterialData material, vec2 uv)
{
#ifdef VLX_BOXES_CUT_OUT
    return findCutOut(material, uv);
#else
    float alpha = material.baseColorFactor.a;

    if(material.baseColorTexture != k_noTexture)
        alpha *= sampleTiled(material.baseColorTexture, uv).a;

    return alpha;
#endif
}

bool isCutOut(MaterialData material, vec2 uv)
{
    return findHoleValue(material, uv * material.repeat) < material.alphaCutoff;
}

#endif
