#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "preview_floor.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec3 right;
    float texelX;
    vec3 up;
    float texelY;
    SceneData scene;
} pc;

const vec3 k_background = vec3(0.024);
const float k_fadeStart = 0.5;
const float k_fadeEnd = 4.0;

void main()
{
    vec2 place = gl_FragCoord.xy * vec2(pc.texelX, pc.texelY) * 2.0 - 1.0;
    vec3 ray = pc.scene.cameraForward + pc.right * place.x - pc.up * place.y;
    vec3 color = k_background;

    if(ray.y < 0.0)
    {
        vec3 position = pc.scene.cameraPosition + ray * (pc.scene.cameraPosition.y / -ray.y);
        float share = 1.0 - smoothstep(k_fadeStart, k_fadeEnd, length(position.xz));

        if(share > 0.0)
            color = mix(k_background, k_floorAlbedo / k_pi * floorIlluminanceAt(pc.scene, position) * pc.scene.exposure, share);
    }

    outColor = vec4(color, 1.0);
}
