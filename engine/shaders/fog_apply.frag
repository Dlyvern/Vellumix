#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "fog_cells.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    FogData fog;
} pc;

const float k_skyRange = 100000.0;
const float k_maxColor = 65000.0;
const int k_cloudSamples = 4;

float cloudShadowAlong(FogData fog, vec3 direction, float range)
{
    SceneData scene = fog.scene;
    float reach = min(range, 3.0 / fog.density);
    float lit = 0.0;

    for(int i = 0; i < k_cloudSamples; ++i)
        lit += cloudShadow(scene, scene.cameraPosition + direction * (reach * (float(i) + 0.5) / float(k_cloudSamples)));

    return lit / float(k_cloudSamples);
}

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

    float opacity = 1.0 - fogTransmittance(fog, camera.y, direction.y, range);

    if(opacity <= 0.0)
        discard;

    float depthPerMetre = dot(direction, fog.scene.cameraForward);
    float near = min(range, fog.reach / depthPerMetre);
    float nearShare = (1.0 - fogTransmittance(fog, camera.y, direction.y, near)) / opacity;
    float sun = cloudShadowAlong(fog, direction, range);
    vec3 soft = fogSkyLight(fog) + fog.scene.ambientIlluminance / k_pi;

    if(fog.sunCells.averagePicture != k_noTexture)
        sun *= mix(1.0, readAverage(fog, fog.sunCells, uv, near * depthPerMetre).r, nearShare);

    if(fog.softCells.averagePicture != k_noTexture)
        soft = mix(soft, readAverage(fog, fog.softCells, uv, near * depthPerMetre).rgb, nearShare);

    vec3 light = soft + fogSunLight(fog, direction) * sun;

    if(fog.lampCells.averagePicture != k_noTexture)
        light += readSmoothAverage(fog, fog.lampCells, uv, near * depthPerMetre).rgb * nearShare;

    outColor = vec4(min(fog.color * light * (opacity * fog.scene.exposure), vec3(k_maxColor)), opacity);
}
