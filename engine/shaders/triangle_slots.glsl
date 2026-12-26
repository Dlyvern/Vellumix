#ifndef TRIANGLE_SLOTS_GLSL
#define TRIANGLE_SLOTS_GLSL

#include "cull_data.glsl"

VisibleItem findVisibleItem(uint slot)
{
    uint first = pc.view * pc.cull.itemCount + pc.cull.batches.values[pc.batch].firstItem;
    uint low = 0u;
    uint high = pc.cull.dispatches.values[pc.view * pc.cull.batchCount + pc.batch].itemCount;

    while(high - low > 1u)
    {
        uint middle = (low + high) / 2u;

        if(pc.cull.visibleItems.values[first + middle].firstSlot <= slot)
            low = middle;
        else
            high = middle;
    }

    return pc.cull.visibleItems.values[first + low];
}

uint getSlotMask(uint slotGroup)
{
    return pc.view * pc.cull.slotGroupsPerView + pc.cull.batches.values[pc.batch].firstSlotGroup + slotGroup;
}

#endif
