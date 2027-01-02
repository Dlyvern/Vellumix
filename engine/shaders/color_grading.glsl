#ifndef VLX_COLOR_GRADING_GLSL
#define VLX_COLOR_GRADING_GLSL

const float k_middleGrey = 0.18;
const float k_almostBlack = 0.000001;
const float k_fullShadowStop = -4.0;
const float k_fullHighlightStop = 3.0;

struct ToneGrading
{
    vec3 color;
    float saturation;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ColorGrading
{
    vec3 red;
    float contrast;
    vec3 green;
    float saturation;
    vec3 blue;
    float padding;
    ToneGrading shadows;
    ToneGrading midtones;
    ToneGrading highlights;
};

vec3 gradeColor(ColorGrading grading, vec3 color)
{
    if(uvec2(grading) == uvec2(0u))
        return color;

    vec3 balanced = max(vec3(dot(grading.red, color), dot(grading.green, color), dot(grading.blue, color)), vec3(0.0));
    float brightness = dot(balanced, vec3(0.2126, 0.7152, 0.0722));

    float stop = log2(max(brightness, k_almostBlack) / k_middleGrey);
    float shadows = 1.0 - smoothstep(k_fullShadowStop, 0.0, stop);
    float highlights = smoothstep(0.0, k_fullHighlightStop, stop);
    float midtones = 1.0 - shadows - highlights;

    vec3 tone = grading.shadows.color * shadows + grading.midtones.color * midtones + grading.highlights.color * highlights;
    float saturation = grading.saturation * (grading.shadows.saturation * shadows + grading.midtones.saturation * midtones + grading.highlights.saturation * highlights);
    vec3 saturated = max(mix(vec3(brightness), balanced, saturation), vec3(k_almostBlack));

    return pow(saturated / k_middleGrey, vec3(grading.contrast)) * k_middleGrey * tone;
}

#endif
