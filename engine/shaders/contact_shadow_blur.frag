#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "contact_shadow_data.glsl"
#include "depth_window.glsl"

layout(location = 0) out float outLit;

const float k_toleranceReachShare = 0.05;
const float k_toleranceRangeShare = 0.002;

void main()
{
    ScreenRayData data = pc.data;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = loadDepth(data, pixel);
    outLit = 1.0;

    if(depth >= 1.0)
        return;

    loadDepthWindow(data, pixel);

    vec2 slope = windowSlope(data, pixel);
    float tolerance = pc.reach * k_toleranceReachShare + distanceFromDepth(data, depth) * k_toleranceRangeShare;
    float sum = 0.0;
    float total = 0.0;

    for(int y = -2; y <= 2; ++y)
    {
        for(int x = -2; x <= 2; ++x)
        {
            float weight = patternWeight(data, pixel, ivec2(x, y), depth, slope, tolerance);

            if(weight <= 0.0)
                continue;

            sum += loadPixel(pc.rawTexture, pixel + ivec2(x, y)).r * weight;
            total += weight;
        }
    }

    outLit = sum / total;
}
