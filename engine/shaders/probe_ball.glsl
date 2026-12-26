#ifndef VLX_PROBE_BALL_GLSL
#define VLX_PROBE_BALL_GLSL

#include "probe_data.glsl"

layout(push_constant) uniform PushConstants
{
    mat4 viewProjection;
    ProbeData probes;
    float exposure;
    float radius;
    vec3 right;
    vec3 up;
} pc;

#endif
