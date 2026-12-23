#version 460

#extension GL_EXT_nonuniform_qualifier : require

layout(constant_id = 0) const bool k_alphaMask = false;

layout(set = 0, binding = 0) uniform sampler2D textures[];

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    mat4 mvp;
    mat3 normalMatrix;
    uint textureIndex;
    float alphaCutoff;
} pc;

const uint k_noTexture = 0xFFFFFFFFu;
const vec3 k_sunDirection = normalize(vec3(0.4, 1.0, 0.3));

void main()
{
    vec3 albedo = vec3(0.8);

    if(pc.textureIndex != k_noTexture)
    {
        vec4 color = texture(textures[nonuniformEXT(pc.textureIndex)], inUv);

        if (k_alphaMask && color.a < pc.alphaCutoff) 
            discard;

        albedo = color.rgb;
    }

    vec3 n = normalize(inNormal);

    if(k_alphaMask && !gl_FrontFacing)
        n = -n;

    float light = max(dot(n, k_sunDirection), 0.0) * 0.8 + 0.2;
    outColor = vec4(albedo * light, 1.0);
}
