#ifndef VLX_TRANSLUCENT_GLSL
#define VLX_TRANSLUCENT_GLSL

#include "bent_background.glsl"
#include "static_mesh.glsl"

const uint k_orderMask = 0x00FFFFFFu;
const uint k_behindScatter = 1u << 24;
const uint k_fartherWalls = 1u << 25;
const uint k_nearestWall = 1u << 26;

bool isPart(uint part)
{
    return (pc.drawOrder & part) != 0u;
}

float loadNearestFace()
{
    return texelFetch(sampler2D(textures[pc.nearestTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).r;
}

Background makeBackground()
{
    return Background(pc.pictureTexture, pc.surfaceTexture, pc.closenessScale, gl_FragCoord.w - gl_FragCoord.z * pc.closenessScale);
}

Shading makeTranslucentShading(MaterialData material, Surface surface)
{
    Shading shading = makeShading(surface, pc.scene.cameraPosition);
    setMirrorColor(shading, mix(vec3(mirrorOf(material.refraction)), surface.albedo, surface.metallic));
    return shading;
}

vec3 tintAlong(vec3 tint, float way)
{
    return pow(max(tint, vec3(1e-4)), vec3(way));
}

vec3 tintOfWall(MaterialData material)
{
    return material.thickness > 0.0 && material.doubleSided != 0u ? sqrt(material.tint) : material.tint;
}

#endif
