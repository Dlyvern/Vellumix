#ifndef VLX_SHADOW_RECEIVERS_GLSL
#define VLX_SHADOW_RECEIVERS_GLSL

const uint k_texelsPerReceiverTile = 8u;
const float k_nearestReceiver = 1e-6;

layout(buffer_reference, std430, buffer_reference_align = 4) buffer ReceiverTiles
{
    uint farthest[];
};

uint getReceiverLevel(uint tilesPerSide, uint level)
{
    uint levelSide = tilesPerSide >> level;
    return (tilesPerSide * tilesPerSide - levelSide * levelSide) / 3u * 4u;
}

#endif
