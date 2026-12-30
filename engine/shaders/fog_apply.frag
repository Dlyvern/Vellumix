#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "fog_front.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    FogData fog;
} pc;

const float k_skyRange = 100000.0;
const float k_maxColor = 65000.0;

void main()
{
    FogData fog = pc.fog;
    vec3 camera = fog.scene.cameraPosition;
    vec2 size = vec2(textureSize(sampler2D(textures[fog.depthTexture], samplers[k_samplerNearestClamp]), 0));
    float depth = texelFetch(sampler2D(textures[fog.depthTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).r;

    vec2 uv = gl_FragCoord.xy / size;
    vec4 world = fog.worldFromScreen * vec4(uv * 2.0 - 1.0, depth, 1.0);
    vec3 offset = world.xyz / world.w - camera;
    float range = length(offset);
    vec3 direction = offset / max(range, 1e-4);

    if(depth >= 1.0)
        range = k_skyRange;

    vec4 inFront = fogInFront(fog, uv, direction, range);

    if(inFront.a <= 0.0)
        discard;

    outColor = vec4(min(inFront.rgb, vec3(k_maxColor)), inFront.a);
}
