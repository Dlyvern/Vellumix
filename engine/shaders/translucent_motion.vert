#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_GOOGLE_include_directive : require

#include "mesh_motion.glsl"
#include "scene_data.glsl"

layout(constant_id = 2) const bool k_sway = false;

layout(location = 0) in uvec3 inPositionAndNormal;
layout(location = 1) in vec2 inUv;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outWorldPosition;
layout(location = 3) flat out uint outMaterialIndex;
layout(location = 4) flat out uint outObjectFlags;
layout(location = 5) out vec3 outNow;
layout(location = 6) out vec3 outBefore;

layout(push_constant) uniform PushConstants
{
    mat4 viewProjection;
    Objects objects;
    Materials materials;
    SceneData scene;
    Instances instances;
    Wind wind;
} pc;

void main()
{
    Instance instance = pc.instances.items[gl_InstanceIndex];
    MotionData motion = MotionData(pc.scene.motion);
    MovedVertex moved = moveVertex(inPositionAndNormal, instance, pc.objects, pc.materials, pc.wind, motion, k_sway);

    gl_Position = pc.viewProjection * moved.position;
    outUv = inUv;
    outNormal = moved.normal;
    outWorldPosition = moved.position.xyz;
    outMaterialIndex = instance.materialIndex;
    outObjectFlags = pc.objects.items[instance.objectIndex].swayAndFlags;
    outNow = (motion.viewProjection * moved.position).xyw;
    outBefore = (motion.previousViewProjection * moved.previousPosition).xyw;
}
