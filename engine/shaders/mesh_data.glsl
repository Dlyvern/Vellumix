#ifndef VLX_MESH_DATA_GLSL
#define VLX_MESH_DATA_GLSL

#include "wind.glsl"

struct ObjectData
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

Plant getPlant(ObjectData object, vec3 position)
{
    return makePlant(object.model[3].xz, position.xz, unpackUnorm2x16(object.swayAndFlags).x, object.foot, object.height);
}

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Objects
{
    ObjectData items[];
};

struct Instance
{
    uint objectIndex;
    uint materialIndex;
};

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Instances
{
    Instance items[];
};

#endif
