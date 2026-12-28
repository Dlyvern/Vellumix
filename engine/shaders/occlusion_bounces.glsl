#ifndef VLX_OCCLUSION_BOUNCES_GLSL
#define VLX_OCCLUSION_BOUNCES_GLSL

vec3 occlusionWithBounces(float openness, vec3 color)
{
    vec3 a = 2.0404 * color - 0.3324;
    vec3 b = -4.7951 * color + 0.6417;
    vec3 c = 2.7552 * color + 0.6903;

    return clamp(((openness * a + b) * openness + c) * openness, vec3(openness), vec3(1.0));
}

#endif
