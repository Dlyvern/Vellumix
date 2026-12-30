#ifndef VLX_MESH_MOTION_GLSL
#define VLX_MESH_MOTION_GLSL

#include "material_data.glsl"
#include "mesh_data.glsl"
#include "packed_vertex.glsl"

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer MotionData
{
    mat4 viewProjection;
    mat4 previousViewProjection;
    Objects previousObjects;
    uint trackedObjectCount;
};

struct MovedVertex
{
    vec4 position;
    vec4 previousPosition;
    vec3 normal;
};

MovedVertex moveVertex(uvec3 positionAndNormal, Instance instance, Objects objects, Materials materials, Wind wind, MotionData motion, bool sways)
{
    ObjectData object = objects.items[instance.objectIndex];
    ObjectData previousObject = object;

    if(instance.objectIndex < motion.trackedObjectCount)
        previousObject = motion.previousObjects.items[instance.objectIndex];

    vec4 position = vec4(getPosition(positionAndNormal, object.vertexGrid), 1.0);

    MovedVertex moved;
    moved.position = object.model * position;
    moved.previousPosition = previousObject.model * position;
    moved.normal = mat3(object.normalX, object.normalY, object.normalZ) * getNormal(positionAndNormal);

    if(sways)
    {
        float amount = materials.items[instance.materialIndex].flutter;

        Plant plant = getPlant(object, moved.position.xyz);
        Lean lean = getLean(wind, instance.objectIndex, plant);
        Flutter flutter = getFlutter(moved.position.xyz, plant, lean, wind.now.time, amount);
        moved.normal = bendNormal(flutterNormal(moved.normal, flutter), moved.position.xyz, plant, lean.tip);
        moved.position.xyz = bend(moved.position.xyz, plant, lean.tip) + getOffset(flutter);

        Plant previousPlant = getPlant(previousObject, moved.previousPosition.xyz);
        Lean previousLean = getPreviousLean(wind, instance.objectIndex, previousPlant);
        Flutter previousFlutter = getFlutter(moved.previousPosition.xyz, previousPlant, previousLean, wind.before.time, amount);
        moved.previousPosition.xyz = bend(moved.previousPosition.xyz, previousPlant, previousLean.tip) + getOffset(previousFlutter);
    }

    return moved;
}

#endif
