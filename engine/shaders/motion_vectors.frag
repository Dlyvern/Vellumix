#version 450 

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require

#include "bindless.glsl"

layout(location = 0) out vec2 outMotion;

layout(push_constant) uniform PushConstants
{
    //matrix that takes a point from this frame's screen to the last frame's screen
    mat4 reprojection; 
    uint depthTexture;
} pc;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec2 size = vec2(textureSize(textures[pc.depthTexture], 0));
    float depth = texelFetch(textures[pc.depthTexture], pixel, 0).r;

    vec2 now = gl_FragCoord.xy / size;

    vec4 previous = pc.reprojection * vec4(now * 2.0 - 1.0, depth, 1.0);

    vec2 before = (previous.xy / previous.w) * 0.5 + 0.5;
    vec2 motion = now - before;

    outMotion = motion;
}