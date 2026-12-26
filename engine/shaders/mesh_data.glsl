#ifndef VLX_MESH_DATA_GLSL
#define VLX_MESH_DATA_GLSL

struct ObjectData
{
    mat4 model;
    mat3 normalMatrix;
};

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
