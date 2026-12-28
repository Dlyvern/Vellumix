#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"
#include "material_data.glsl"
#include "octahedral.glsl"

layout(constant_id = 0) const bool k_alphaMask = false;

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 3) flat in uint inMaterialIndex;

layout(location = 0) out vec4 outAlbedo;
layout(location = 1) out vec2 outNormal;
layout(location = 2) out float outDistance;
layout(location = 3) out vec3 outEmissive;

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ProbeLook
{
    vec3 position;
};

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
    layout(offset = 80) ProbeLook look;
} pc;

const float k_maxEmissive = 60000.0;

vec4 sampleMaterialTexture(uint index, vec2 uv)
{
    return texture(sampler2D(textures[nonuniformEXT(index)], samplers[k_samplerLinearRepeat]), uv);
}

float gradientNoise(vec2 pixel)
{
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

void main()
{
    MaterialData material = pc.materials.items[inMaterialIndex];

    vec4 baseColor = material.baseColorFactor;

    if(material.baseColorTexture != k_noTexture)
        baseColor *= sampleMaterialTexture(material.baseColorTexture, inUv);

    if(k_alphaMask && baseColor.a <= gradientNoise(gl_FragCoord.xy))
        discard;

    vec3 emissive = material.emissive;

    if(material.emissiveTexture != k_noTexture)
        emissive *= sampleMaterialTexture(material.emissiveTexture, inUv).rgb;

    vec3 normal = normalize(inNormal);
    float reach = length(inWorldPosition - pc.look.position);
    bool insideOut = !k_alphaMask && material.doubleSided == 0u && !gl_FrontFacing;
    vec3 subsurface = material.subsurfaceColor * material.subsurface;
    bool shinesThrough = subsurface != vec3(0.0) && emissive == vec3(0.0);

    outAlbedo = vec4(baseColor.rgb, shinesThrough ? 0.0 : 1.0);
    outNormal = octahedralEncode(gl_FrontFacing ? normal : -normal);
    outDistance = insideOut ? -reach : reach;
    outEmissive = shinesThrough ? subsurface : min(emissive, vec3(k_maxEmissive));
}
