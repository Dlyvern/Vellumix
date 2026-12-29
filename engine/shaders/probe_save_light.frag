#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "probe_fill.glsl"
#include "probe_light.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out uint outWord;

vec4 fetchTile(uint source, uint side, uint texel)
{
    uint slot = pc.tiles.items[inItem].slot;
    ivec2 tile = ivec2(slot % pc.sourceColumns, slot / pc.sourceColumns);

    return fetchProbeSource(source, tile * int(side + 2u) + 1 + ivec2(texel % side, texel / side));
}

uint packSky(uint source, uint side, uint word)
{
    vec4 sky;

    for(uint i = 0u; i < 4u; ++i)
        sky[i] = fetchTile(source, side, word * 4u + i).r;

    return packUnorm4x8(sky);
}

void main()
{
    ivec2 local = ivec2(gl_FragCoord.xy) - inOrigin;
    uint word = uint(local.y) * pc.tileSize.x + uint(local.x);

    if(word < k_softSkyStart)
        outWord = packLight(fetchTile(0u, k_softSide, word).rgb);
    else if(word < k_sharpStart)
        outWord = packSky(1u, k_softSide, word - k_softSkyStart);
    else if(word < k_sharpSkyStart)
        outWord = packLight(fetchTile(2u, k_sharpSide, word - k_sharpStart).rgb);
    else
        outWord = packSky(3u, k_sharpSide, word - k_sharpSkyStart);
}
