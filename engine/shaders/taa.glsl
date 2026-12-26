#ifndef VLX_TAA_GLSL
#define VLX_TAA_GLSL

const float k_maxColor = 65000.0;

float maxComponent(vec3 value)
{
    return max(value.r, max(value.g, value.b));
}

vec3 compress(vec3 color)
{
    color = min(max(color, vec3(0.0)), vec3(k_maxColor));
    return color / (1.0 + maxComponent(color));
}

vec3 expand(vec3 color)
{
    color = max(color, vec3(0.0));
    return color / max(1.0 - maxComponent(color), 1.0 / k_maxColor);
}

#endif
