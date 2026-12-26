#version 460
#extension GL_EXT_buffer_reference : require

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outWorldPosition;
layout(location = 3) flat out uint outMaterialIndex;

invariant gl_Position;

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

layout(push_constant) uniform PushConstants
{
    mat4 viewProjection;
    Objects objects;
    layout(offset = 88) Instances instances;
} pc;

void main()
{
    Instance instance = pc.instances.items[gl_InstanceIndex];
    ObjectData object = pc.objects.items[instance.objectIndex];
    vec4 worldPosition = object.model * vec4(inPosition, 1.0);
    gl_Position = pc.viewProjection * worldPosition;
    outUv = inUv;
    outNormal = object.normalMatrix * inNormal;
    outWorldPosition = worldPosition.xyz;
    outMaterialIndex = instance.materialIndex;
}
