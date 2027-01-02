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
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outWorldPosition;
layout(location = 3) flat out uint outMaterialIndex;
layout(location = 4) flat out uint outObjectFlags;

invariant gl_Position;

layout(push_constant) uniform PushConstants
{
    mat4 viewProjection;
    Objects objects;
    Materials materials;
    layout(offset = 88) Instances instances;
    Wind wind;
} pc;

void main()
{
    Instance instance = pc.instances.items[gl_InstanceIndex];
    ObjectData object = pc.objects.items[instance.objectIndex];
    vec4 worldPosition = object.model * vec4(getPosition(inPositionAndNormal, object.vertexGrid), 1.0);
    vec3 normal = mat3(object.normalX, object.normalY, object.normalZ) * getNormal(inPositionAndNormal);

    if(k_sway)
    {
        Plant plant = getPlant(object, worldPosition.xyz);
        Lean lean = getLean(pc.wind, instance.objectIndex, plant);
        Flutter flutter = getFlutter(worldPosition.xyz, plant, lean, pc.wind.now.time, pc.materials.items[instance.materialIndex].flutter);

        normal = bendNormal(flutterNormal(normal, flutter), worldPosition.xyz, plant, lean.tip);
        worldPosition.xyz = bend(worldPosition.xyz, plant, lean.tip) + getOffset(flutter);
    }

    gl_Position = pc.viewProjection * worldPosition;
    outUv = inUv;
    outNormal = normal;
    outWorldPosition = worldPosition.xyz;
    outMaterialIndex = instance.materialIndex;
    outObjectFlags = object.swayAndFlags;
}
