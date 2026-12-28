#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "material_data.glsl"
#include "mesh_data.glsl"
#include "packed_vertex.glsl"

layout(constant_id = 2) const bool k_sway = false;

layout(location = 0) in uvec3 inPositionAndNormal;
layout(location = 1) in vec2 inUv;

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
    uint trackedObjectCount;
};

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
    ObjectData object = pc.objects.items[instance.objectIndex];
    ObjectData previousObject = object;

    if(instance.objectIndex < pc.motion.trackedObjectCount)
        previousObject = pc.motion.previousObjects.items[instance.objectIndex];

    vec4 position = vec4(getPosition(inPositionAndNormal, object.vertexGrid), 1.0);
    vec4 worldPosition = object.model * position;
    vec4 previousPosition = previousObject.model * position;

    if(k_sway)
    {
        float amount = pc.materials.items[instance.materialIndex].flutter;

        Plant plant = getPlant(object, worldPosition.xyz);
        Lean lean = getLean(pc.wind, instance.objectIndex, plant);
        Flutter flutter = getFlutter(worldPosition.xyz, plant, lean, pc.wind.now.time, amount);
        worldPosition.xyz = bend(worldPosition.xyz, plant, lean.tip) + getOffset(flutter);

        Plant previousPlant = getPlant(previousObject, previousPosition.xyz);
        Lean previousLean = getPreviousLean(pc.wind, instance.objectIndex, previousPlant);
        Flutter previousFlutter = getFlutter(previousPosition.xyz, previousPlant, previousLean, pc.wind.before.time, amount);
        previousPosition.xyz = bend(previousPosition.xyz, previousPlant, previousLean.tip) + getOffset(previousFlutter);
    }

    gl_Position = pc.viewProjection * worldPosition;
    outUv = inUv;
    outNow = (pc.motion.viewProjection * worldPosition).xyw;
    outBefore = (pc.motion.previousViewProjection * previousPosition).xyw;
    outMaterialIndex = instance.materialIndex;
}
