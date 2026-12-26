#ifndef CULL_DATA_GLSL
#define CULL_DATA_GLSL

#extension GL_EXT_buffer_reference : require

const uint k_itemsPerGroup = 64u;
const uint k_maxPlanes = 12u;

const uint k_startsObject = 1u;
const uint k_transparent = 2u;

const uint k_onlyLightBlockers = 1u;
const uint k_onlyMovedObjects = 2u;

struct Bounds
{
    float minimum[3];
    float maximum[3];
};

struct Object
{
    mat4 model;
    vec4 normalMatrix[3];
};

struct Item
{
    uint firstVertex;
    uint flags;
    uint firstLevel;
    uint levelCount;
};

struct Level
{
    uint firstIndex;
    uint indexCount;
    float error;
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
};

layout(push_constant) uniform PushConstants
{
    Cull cull;
} pc;

#endif
