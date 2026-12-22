#version 460
#extension GL_EXT_nonuniform_qualifier : require

layout(set = 0, binding = 0) uniform sampler2D textures[];

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    mat4 mvp;
    uint textureIndex;
} pc;

void main()
{
    outColor = texture(textures[nonuniformEXT(pc.textureIndex)], inUv);
}
