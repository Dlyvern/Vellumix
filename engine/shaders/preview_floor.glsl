#ifndef VLX_PREVIEW_FLOOR_GLSL
#define VLX_PREVIEW_FLOOR_GLSL

#include "ibl.glsl"
#include "preview_shadow.glsl"
#include "preview_studio.glsl"
#include "scene_data.glsl"

vec3 floorIlluminance(SceneData scene, float lampShare, float softShare)
{
    vec3 lamp = scene.sunIlluminance * scene.sunDirection.y;
    vec3 soft = sampleSkyIrradiance(scene.iblTexture, vec3(0.0, 1.0, 0.0)) * scene.skyScale;

    return lamp * lampShare + soft * softShare;
}

vec3 floorIlluminanceAt(SceneData scene, vec3 position)
{
    float covered = pow(k_ballRadius / length(vec3(position.x, k_ballRadius, position.z)), 3.0);
    return floorIlluminance(scene, previewShadow(scene, position), 1.0 - covered);
}

#endif
