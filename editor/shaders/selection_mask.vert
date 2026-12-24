#version 460

layout(location = 0) in vec3 inPosition;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec2 outUv;

layout(push_constant) uniform PushConstants
{
    mat4 modelViewProjection;
    uint baseColorTexture;
    float alphaCutoff;
} pc;

void main()
{
    gl_Position = pc.modelViewProjection * vec4(inPosition, 1.0);
    outUv = inUv;
}
