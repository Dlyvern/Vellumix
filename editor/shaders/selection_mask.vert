#version 460

#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "mesh_data.glsl"
#include "packed_vertex.glsl"

layout(constant_id = 2) const bool k_sway = false;

layout(location = 0) in uvec3 inPositionAndNormal;
layout(location = 1) in vec2 inUv;

layout(location = 0) out vec2 outUv;

layout(push_constant) uniform PushConstants
{
    mat4 matrix;
    uint baseColorTexture;
    float alphaCutoff;
    uint entityValue;
    float flutter;
    Objects objects;
    Wind wind;
    uint object;
    vec2 repeat;
} pc;

vec4 getMovingPosition()
{
    ObjectData object = pc.objects.items[pc.object];
    vec3 position = (object.model * vec4(getPosition(inPositionAndNormal, object.vertexGrid), 1.0)).xyz;

    Plant plant = getPlant(object, position);
    Lean lean = getLean(pc.wind, pc.object, plant);
    Flutter flutter = getFlutter(position, plant, lean, pc.wind.now.time, pc.flutter);

    return vec4(bend(position, plant, lean.tip) + getOffset(flutter), 1.0);
}

void main()
{
    gl_Position = pc.matrix *(k_sway ? getMovingPosition() : vec4(getGridPosition(inPositionAndNormal), 1.0));
    outUv = inUv * pc.repeat;
}
