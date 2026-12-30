#ifndef VLX_TILED_TEXTURE_GLSL
#define VLX_TILED_TEXTURE_GLSL

#include "bindless.glsl"

const uint k_firstSamplerBit = 28u;
const uint k_firstLevelBit = 24u;
const uint k_textureMask = (1u << k_firstLevelBit) - 1u;

vec4 sampleTiled(uint tiledTexture, vec2 uv, float bias)
{
    return texture(sampler2D(textures[nonuniformEXT(tiledTexture & k_textureMask)], samplers[nonuniformEXT(tiledTexture >> k_firstSamplerBit)]), uv, bias);
}

vec4 sampleTiled(uint tiledTexture, vec2 uv)
{
    return texture(sampler2D(textures[nonuniformEXT(tiledTexture & k_textureMask)], samplers[nonuniformEXT(tiledTexture >> k_firstSamplerBit)]), uv);
}

uint getMissingLevels(uint tiledTexture)
{
    return (tiledTexture >> k_firstLevelBit) & 15u;
}

#endif
