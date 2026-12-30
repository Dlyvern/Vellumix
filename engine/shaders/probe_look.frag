#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "material_data.glsl"
#include "octahedral.glsl"
#include "tiled_texture.glsl"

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
    float padding;
    uvec2 boxValues;
};

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
    layout(offset = 80) ProbeLook look;
} pc;

const float k_maxEmissive = 60000.0;

vec4 sampleMaterialTexture(uint index, vec2 uv)
{
    return sampleTiled(index, uv);
}

uvec2 findBoxValues()
{
    return pc.look.boxValues;
}

float findBrightestGlow()
{
    return k_maxEmissive;
}

#include "material_inputs.glsl"

float gradientNoise(vec2 pixel)
{
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

bool isHole(MaterialData material, vec2 uv)
{
    float alpha = material.baseColorFactor.a;

    if(material.baseColorTexture != k_noTexture)
        alpha *= sampleMaterialTexture(material.baseColorTexture, uv).a;

    return alpha <= gradientNoise(gl_FragCoord.xy);
}

void main()
{
    MaterialData material = pc.materials.items[inMaterialIndex];

    vec2 uv = inUv * material.repeat;
    MaterialInputs inputs = loadMaterialInputs(material, uv);

    if(k_alphaMask && isHole(material, uv))
        discard;

    vec3 normal = normalize(inNormal);
    float reach = length(inWorldPosition - pc.look.position);
    bool insideOut = !k_alphaMask && material.doubleSided == 0u && !gl_FrontFacing;
    bool shinesThrough = inputs.subsurface != vec3(0.0) && inputs.emissive == vec3(0.0);

    outAlbedo = vec4(inputs.baseColor, shinesThrough ? 0.0 : 1.0);
    outNormal = octahedralEncode(gl_FrontFacing ? normal : -normal);
    outDistance = insideOut ? -reach : reach;
    outEmissive = shinesThrough ? inputs.subsurface : min(inputs.emissive, vec3(k_maxEmissive));
}
