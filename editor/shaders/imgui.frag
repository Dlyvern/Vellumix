#version 460
#extension GL_EXT_nonuniform_qualifier : require

layout(set = 0, binding = 0) uniform sampler2D textures[];

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec4 inColor;

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec2 scale;
    vec2 translate;
    uint textureIndex;
} pc;

vec3 srgbToLinear(vec3 color)
{
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), color));
}

void main()
{
    vec4 color = vec4(srgbToLinear(inColor.rgb), inColor.a);
    outColor = color * texture(textures[nonuniformEXT(pc.textureIndex)], inUv);
}
