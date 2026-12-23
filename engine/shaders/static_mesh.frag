#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require

layout(constant_id = 0) const bool k_alphaMask = false;

layout(set = 0, binding = 0) uniform sampler2D textures[];

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 0) out vec4 outColor;

struct MaterialData
{
    uint baseColorTexture;
    uint normalTexture;
    float alphaCutoff;
    uint padding;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Materials
{
    MaterialData items[];
};

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
    layout(offset = 80) uint materialIndex;
} pc;

const uint k_noTexture = 0xFFFFFFFFu;
const vec3 k_sunDirection = normalize(vec3(0.4, 1.0, 0.3));

vec3 applyNormalMap(vec3 n, vec3 sampled)
{
    vec3 dpdx = dFdx(inWorldPosition);
    vec3 dpdy = dFdy(inWorldPosition);
    vec2 duvdx = dFdx(inUv);
    vec2 duvdy = dFdy(inUv);

    vec3 dpdyPerp = cross(dpdy, n);
    vec3 dpdxPerp = cross(n, dpdx);
    vec3 t = dpdyPerp * duvdx.x + dpdxPerp * duvdy.x;
    vec3 b = dpdyPerp * duvdx.y + dpdxPerp * duvdy.y;

    float lengthSquared = max(dot(t, t), dot(b, b));

    if(lengthSquared <= 0.0)
        return n;

    float scale = inversesqrt(lengthSquared);
    return normalize(mat3(t * scale, b * scale, n) * sampled);
}

void main()
{
    MaterialData material = pc.materials.items[pc.materialIndex];

    vec3 albedo = vec3(0.8);

    if(material.baseColorTexture != k_noTexture)
    {
        vec4 color = texture(textures[nonuniformEXT(material.baseColorTexture)], inUv);

        if (k_alphaMask && color.a < material.alphaCutoff) 
            discard;

        albedo = color.rgb;
    }

    vec3 n = normalize(inNormal);

    if(k_alphaMask && !gl_FrontFacing)
        n = -n;

    if(material.normalTexture != k_noTexture)
    {
        vec2 xy = texture(textures[nonuniformEXT(material.normalTexture)], inUv).rg * 2.0 - 1.0;
        vec3 sampled = vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0)));
        n = applyNormalMap(n, sampled);
    }

    float light = max(dot(n, k_sunDirection), 0.0) * 0.8 + 0.2;
    outColor = vec4(albedo * light, 1.0);
}
