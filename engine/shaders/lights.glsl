#ifndef VLX_LIGHTS_GLSL
#define VLX_LIGHTS_GLSL

#include "scene_data.glsl"

const uvec3 k_clusterCounts = uvec3(16u, 9u, 24u);
const float k_minLightDistance = 0.01;

LightCluster findCluster(SceneData scene, vec2 fragCoord, vec3 position)
{
    float viewDepth = max(dot(position - scene.cameraPosition, scene.cameraForward), 1e-4);
    float slice = log2(viewDepth) * scene.clusterSliceScale + scene.clusterSliceBias;

    uvec3 cluster = uvec3(max(vec3(fragCoord * scene.clusterTileScale, slice), vec3(0.0)));
    cluster = min(cluster, k_clusterCounts - 1u);

    return scene.lightClusters.items[(cluster.z * k_clusterCounts.y + cluster.y) * k_clusterCounts.x + cluster.x];
}

float lightShare(Light light, float distanceSquared, vec3 l)
{
    float ratio = distanceSquared / (light.range * light.range);
    float window = clamp(1.0 - ratio * ratio, 0.0, 1.0);
    float cone = clamp(dot(-l, light.direction) * light.coneScale + light.coneOffset, 0.0, 1.0);

    return window * window * cone * cone;
}

vec3 lightIlluminance(Light light, vec3 toLight, vec3 l)
{
    float distanceSquared = dot(toLight, toLight);
    return light.intensity * lightShare(light, distanceSquared, l) / max(distanceSquared, k_minLightDistance * k_minLightDistance);
}

#endif
