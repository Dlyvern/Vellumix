#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "mesh_motion.glsl"

layout(constant_id = 2) const bool k_sway = false;

layout(location = 0) in uvec3 inPositionAndNormal;
layout(location = 1) in vec2 inUv;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec3 outNow;
layout(location = 2) out vec3 outBefore;
layout(location = 3) flat out uint outMaterialIndex;
layout(location = 4) out vec3 outNormal;
layout(location = 5) out vec3 outWorldPosition;

invariant gl_Position;

layout(push_constant) uniform PushConstants
{
    mat4 viewProjection;
    Objects objects;
    Materials materials;
    layout(offset = 80) MotionData motion;
    layout(offset = 88) Instances instances;
    Wind wind;
} pc;

void main()
{
    Instance instance = pc.instances.items[gl_InstanceIndex];
    MovedVertex moved = moveVertex(inPositionAndNormal, instance, pc.objects, pc.materials, pc.wind, pc.motion, k_sway);

    gl_Position = pc.viewProjection * moved.position;
    outUv = inUv;
    outNow = (pc.motion.viewProjection * moved.position).xyw;
    outBefore = (pc.motion.previousViewProjection * moved.previousPosition).xyw;
    outMaterialIndex = instance.materialIndex;
    outNormal = moved.normal;
    outWorldPosition = moved.position.xyz;
}
