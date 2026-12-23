#version 460

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec3 outNormal;

layout(push_constant) uniform PushConstants
{
    mat4 mvp;
    mat3 normalMatrix;
    uint textureIndex;
    float alphaCutoff;
} pc;

void main()
{
    gl_Position = pc.mvp * vec4(inPosition, 1.0);
    outUv = inUv;
    outNormal = pc.normalMatrix * inNormal;
}
