#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "sky_composite.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outHazeOpacity;

void main()
{
    SkyPixel pixel = shadeSky();

    outColor = pixel.color;
    outHazeOpacity = vec4(pixel.hazeOpacity, 0.0, 0.0, 1.0);
}
