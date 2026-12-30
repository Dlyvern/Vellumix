#ifndef VLX_BACKGROUND_BLUR_GLSL
#define VLX_BACKGROUND_BLUR_GLSL

const float k_varianceScale = 256.0;
const float k_distanceScale = 1.0 / 64.0;
const float k_farthestSurface = 500.0;
const float k_sameDistance = 0.003;

struct Scatter
{
    float spread;
    float surfaceDistance;
    float distanceVariance;
};

vec3 packScatter(float roughness, float surfaceDistance)
{
    float spread = 0.5 * roughness * roughness;
    float scaledDistance = min(surfaceDistance, k_farthestSurface) * k_distanceScale;

    return spread * spread * k_varianceScale * vec3(1.0, scaledDistance, scaledDistance * scaledDistance);
}

Scatter unpackScatter(vec3 packedScatter)
{
    float average = packedScatter.y / packedScatter.x;
    float variance = max(packedScatter.z / packedScatter.x - average * average * (1.0 + k_sameDistance), 0.0);

    return Scatter(sqrt(packedScatter.x / k_varianceScale), average / k_distanceScale, variance / (k_distanceScale * k_distanceScale));
}

float packDrawOrder(uint order)
{
    return unpackHalf2x16(1024u + min(order, 30000u)).x;
}

float spreadAt(Scatter scatter, float closeness)
{
    float gap = max(1.0 - scatter.surfaceDistance * closeness, 0.0);

    return scatter.spread * sqrt(gap * gap + scatter.distanceVariance * closeness * closeness);
}

#endif
