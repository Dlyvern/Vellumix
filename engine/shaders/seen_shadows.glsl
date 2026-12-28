#ifndef VLX_SEEN_SHADOWS_GLSL
#define VLX_SEEN_SHADOWS_GLSL

#include "cull_data.glsl"

bool isShadowSeen(uint view, vec3 center, vec3 reach)
{
    uint side = pc.cull.views.values[view].receiverTilesPerSide;
    vec3 place = vec3(0.0);

    for(int axis = 0; axis < 3; ++axis)
        place[axis] = dot(pc.cull.views.values[view].toReceivers[axis], vec4(center, 1.0));

    float limit = float(side - 1u);
    vec2 spread = reach.xy + pc.cull.views.values[view].receiverSpread;
    uvec2 first = uvec2(clamp(place.xy - spread, 0.0, limit));
    uvec2 last = uvec2(clamp(place.xy + spread, 0.0, limit));
    uint level = 0u;

    while(any(greaterThan(last - first, uvec2(2u))))
    {
        first >>= 1u;
        last >>= 1u;
        ++level;
    }

    ReceiverTiles receivers = pc.cull.views.values[view].receivers;
    uint firstTile = getReceiverLevel(side, level);
    uint levelSide = side >> level;
    uint farthest = 0u;

    for(uint y = first.y; y <= last.y; ++y)
    {
        for(uint x = first.x; x <= last.x; ++x)
            farthest = max(farthest, receivers.farthest[firstTile + y * levelSide + x]);
    }

    return farthest != 0u && place.z - reach.z <= uintBitsToFloat(farthest);
}

bool isShadowSeen(uint view, Bounds bounds)
{
    if(pc.cull.views.values[view].receiverTilesPerSide == 0u)
        return true;

    vec3 minimum = vec3(bounds.minimum[0], bounds.minimum[1], bounds.minimum[2]);
    vec3 maximum = vec3(bounds.maximum[0], bounds.maximum[1], bounds.maximum[2]);
    vec3 halfSize = (maximum - minimum) * 0.5;
    vec3 reach = vec3(0.0);

    for(int axis = 0; axis < 3; ++axis)
        reach[axis] = dot(abs(pc.cull.views.values[view].toReceivers[axis].xyz), halfSize);

    return isShadowSeen(view, (minimum + maximum) * 0.5, reach);
}

bool isShadowSeen(uint view, vec3 center, float radius)
{
    if(pc.cull.views.values[view].receiverTilesPerSide == 0u)
        return true;

    vec3 reach = vec3(0.0);

    for(int axis = 0; axis < 3; ++axis)
        reach[axis] = radius * length(pc.cull.views.values[view].toReceivers[axis].xyz);

    return isShadowSeen(view, center, reach);
}

#endif
