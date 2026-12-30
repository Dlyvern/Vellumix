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
    uint tiled;
} pc;

void main()
{
    vec2 place = gl_FragCoord.xy * vec2(pc.texelX, pc.texelY) * 2.0 - 1.0;
    vec3 ray = pc.scene.cameraForward + pc.right * place.x - pc.up * place.y;
    vec3 color = k_background;

    if(pc.tiled != 0u)
    {
        color = lookIntoStudio(pc.scene.cameraPosition, normalize(ray), 2.0 * pc.texelY * length(pc.up), floorIlluminance(pc.scene, 1.0, 1.0), pc.scene.exposure);
    }
    else if(ray.y < 0.0)
    {
        vec3 position = pc.scene.cameraPosition + ray * (pc.scene.cameraPosition.y / -ray.y);
        float share = floorShare(position);

        if(share > 0.0)
            color = mix(k_background, k_floorAlbedo / k_pi * floorIlluminanceAt(pc.scene, position) * pc.scene.exposure, share);
    }

    outColor = vec4(color, 1.0);
}
