#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "mesh_data.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec3 outNow;
layout(location = 2) out vec3 outBefore;
layout(location = 3) flat out uint outMaterialIndex;

invariant gl_Position;

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer MotionData
{
    mat4 viewProjection;
    mat4 previousViewProjection;
    Objects previousObjects;
};

layout(push_constant) uniform PushConstants
{
    mat4 viewProjection;
    Objects objects;
    layout(offset = 80) MotionData motion;
    layout(offset = 88) Instances instances;
} pc;

void main()
{
    Instance instance = pc.instances.items[gl_InstanceIndex];
    ObjectData object = pc.objects.items[instance.objectIndex];
    vec4 worldPosition = object.model * vec4(inPosition, 1.0);
    vec4 previousPosition = pc.motion.previousObjects.items[instance.objectIndex].model * vec4(inPosition, 1.0);

    gl_Position = pc.viewProjection * worldPosition;
    outUv = inUv;
    outNow = (pc.motion.viewProjection * worldPosition).xyw;
    outBefore = (pc.motion.previousViewProjection * previousPosition).xyw;
    outMaterialIndex = instance.materialIndex;
}
