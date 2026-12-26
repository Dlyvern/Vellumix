#ifndef DETAIL_LEVELS_GLSL
#define DETAIL_LEVELS_GLSL

#include "cull_data.glsl"

float getDistance(vec3 viewer, Bounds bounds)
{
    vec3 minimum = vec3(bounds.minimum[0], bounds.minimum[1], bounds.minimum[2]);
    vec3 maximum = vec3(bounds.maximum[0], bounds.maximum[1], bounds.maximum[2]);

    return length(max(max(minimum - viewer, viewer - maximum), vec3(0.0)));
}

uint chooseLevel(uint view, Item item, uint object)
{
    uint level = item.firstLevel;

    if(item.levelCount == 1u)
        return level;

    float distance = getDistance(pc.cull.views.values[view].viewer, pc.cull.bounds.values[object]);
    float allowedError = pc.cull.views.values[view].error + pc.cull.views.values[view].errorPerMetre * distance;
    float scale = getScale(mat3(pc.cull.objects.values[object].model));

    for(uint i = 1u; i < item.levelCount; ++i)
    {
        if(pc.cull.levels.values[item.firstLevel + i].error * scale > allowedError)
            break;

        level = item.firstLevel + i;
    }

    return level;
}

#endif
