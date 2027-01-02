#ifndef CULL_DATA_GLSL
#define CULL_DATA_GLSL

#extension GL_EXT_buffer_reference : require

#include "shadow_receivers.glsl"
#include "wind.glsl"

const uint k_itemsPerGroup = 64u;
const uint k_maxPlanes = 12u;

const uint k_startsObject = 1u;
const uint k_translucent = 2u;
const uint k_doubleSided = 4u;
const uint k_sways = 8u;

const uint k_noBounds = 0xFFFFFFFFu;

const uint k_slotsPerGroup = 64u;

const uint k_onlyMovedObjects = 1u;

struct Bounds
{
    float minimum[3];
    float maximum[3];
};

struct Object
{
    mat4 model;
    vec3 normalX;
    uint swayAndFlags;
    vec3 normalY;
    float foot;
    vec3 normalZ;
    float height;
    vec4 vertexGrid;
};

struct Item
{
    uint firstVertex;
    uint flags;
    uint firstLevel;
    uint levelCount;
    uint ownBounds;
};

struct Level
{
    uint firstIndex;
    uint indexCount;
    float error;
    uint firstTriangleGroup;
    uint triangleGroupCount;
};

struct TriangleGroup
{
    uint indexOffset;
    uint indexCount;
    float center[3];
    float radius;
    uint facing;
};

struct Instance
{
    uint objectIndex;
    uint materialIndex;
};

struct ItemGroup
{
    uint firstGroup;
    uint batch;
    uint endsBatch;
};

struct DrawCommand
{
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int vertexOffset;
    uint firstInstance;
};

struct VisibleItem
{
    uint item;
    uint level;
    uint firstSlot;
    uint triangleGroupCount;
};

struct BatchDispatch
{
    uint slotGroupCount;
    uint groupCountY;
    uint groupCountZ;
    uint itemCount;
};

struct SlotMask
{
    uvec2 visible;
    uvec2 starts;
};

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer TriangleGroups
{
    TriangleGroup values[];
};

struct Batch
{
    TriangleGroups triangleGroups;
    uint firstItem;
    uint firstSlotGroup;
    uint slotLimit;
    uint firstCommand;
};

layout(buffer_reference, std430, buffer_reference_align = 4) buffer Counter
{
    uint objects;
    uint trianglesLow;
    uint trianglesHigh;
};

struct View
{
    vec4 planes[k_maxPlanes];
    Counter counter;
    uint planeCount;
    uint drawFilter;
    vec3 viewer;
    float errorPerMetre;
    float error;
    vec4 eye;
    vec4 toReceivers[3];
    ReceiverTiles receivers;
    uint receiverTilesPerSide;
    float receiverSpread;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Views
{
    View values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer ObjectBounds
{
    Bounds values[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Objects
{
    Object values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Items
{
    Item values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Levels
{
    Level values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Instances
{
    Instance values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer ItemGroups
{
    ItemGroup values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) writeonly buffer DrawCommands
{
    DrawCommand values[];
};

layout(buffer_reference, std430, buffer_reference_align = 8) buffer VisibleMasks
{
    uvec2 values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) writeonly buffer DrawCounts
{
    uint values[];
};

layout(buffer_reference, std430, buffer_reference_align = 8) readonly buffer Batches
{
    Batch values[];
};

layout(buffer_reference, std430, buffer_reference_align = 4) buffer Numbers
{
    uint values[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) buffer VisibleItems
{
    VisibleItem values[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) buffer BatchDispatches
{
    BatchDispatch values[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) buffer SlotMasks
{
    SlotMask values[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Cull
{
    Views views;
    ObjectBounds bounds;
    Objects objects;
    Items items;
    Levels levels;
    Instances instances;
    ItemGroups groups;
    DrawCommands commands;
    VisibleMasks masks;
    DrawCounts counts;
    uint itemCount;
    uint groupCount;
    uint batchCount;
    uint trackedObjectCount;
    Objects previousObjects;
    Batches batches;
    Numbers itemLevels;
    Numbers slotsPerItemGroup;
    VisibleItems visibleItems;
    BatchDispatches dispatches;
    SlotMasks slotMasks;
    Numbers commandsPerSlotGroup;
    uint commandsPerView;
    uint slotGroupsPerView;
    uint hasWind;
    Wind wind;
    ObjectBounds ownBounds;
};

layout(push_constant) uniform PushConstants
{
    Cull cull;
    uint view;
    uint batch;
} pc;

uint countBits(uvec2 mask)
{
    return uint(bitCount(mask.x) + bitCount(mask.y));
}

uvec2 maskBelow(uint bit)
{
    if(bit < 32u)
        return uvec2((1u << bit) - 1u, 0u);

    return uvec2(0xFFFFFFFFu, (1u << (bit - 32u)) - 1u);
}

float getScale(mat3 model)
{
    return max(max(length(model[0]), length(model[1])), length(model[2]));
}

bool sways(Item item)
{
    return pc.cull.hasWind != 0u && (item.flags & k_sways) != 0u;
}

Plant getPlant(uint object)
{
    Object found = pc.cull.objects.values[object];

    return makePlant(found.model[3].xz, found.model[3].xz, unpackUnorm2x16(found.swayAndFlags).x, found.foot, found.height);
}

void addTriangles(uint view, uint triangles)
{
    uint before = atomicAdd(pc.cull.views.values[view].counter.trianglesLow, triangles);

    if(before + triangles < before)
        atomicAdd(pc.cull.views.values[view].counter.trianglesHigh, 1u);
}

#endif
