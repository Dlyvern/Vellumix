#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bounced_light.glsl"
#include "occlusion_bounces.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
    uint hazeTexture;
    uint occlusionTexture;
} pc;

const float k_leastBlocked = 1e-3;

void main()
{
    ScreenRayData data = pc.rays;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 bounced = loadBounced(data, pixel);

    if(bounced == vec4(0.0))
        discard;

    vec4 diffuse = loadPixel(data.diffuseTexture, pixel);
    vec3 color = diffuse.rgb * diffuse.rgb;
    float openness = diffuse.a;
    float replaced = min(bounced.a, 1.0);

    if(pc.occlusionTexture != k_noTexture)
        openness = min(openness, loadPixel(pc.occlusionTexture, pixel).a);

    vec3 assumed = occlusionWithBounces(openness, color);
    float unconfirmed = clamp(1.0 - replaced / max(1.0 - openness, k_leastBlocked), 0.0, 1.0);
    vec3 remaining = min(openness, 1.0 - replaced) + (assumed - openness) * unconfirmed;
    vec3 change = color * (bounced.rgb + loadPixel(data.softLightTexture, pixel).rgb * (remaining - assumed));

    if(pc.hazeTexture != k_noTexture)
        change *= 1.0 - loadPixel(pc.hazeTexture, pixel).r;

    outColor = vec4(change, 0.0);
}
