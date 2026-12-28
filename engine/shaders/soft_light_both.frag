#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "soft_light.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outReflection;
layout(location = 2) out vec4 outRadiance;

void main()
{
    SoftPixel pixel = shadeSoftLight();

    outColor = vec4(pixel.color, 0.0);
    outReflection = vec4(pixel.reflection, 0.0);
    outRadiance = vec4(pixel.radiance, 0.0);
}
