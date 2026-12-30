#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_GOOGLE_include_directive : require

#include "background_blur.glsl"
#include "fog_front.glsl"
#include "haze.glsl"
#include "translucent.glsl"
#include "translucent_reflection.glsl"

const float k_behindShare = 1.01;
const float k_ownShare = 0.2;
const float k_ownBody = 1.1;

layout(location = 0, index = 0) out vec4 outLight;
layout(location = 0, index = 1) out vec4 outPassed;

struct ScatterPlace
{
    bool behind;
    bool isScatter;
};

vec3 addAirInFront(vec3 light, vec3 passed)
{
    SceneData scene = pc.scene;
    vec3 offset = inWorldPosition - scene.cameraPosition;

    if(scene.sky != uvec2(0u))
    {
        SkyData sky = SkyData(scene.sky);
        ProbeData probes = scene.probes;
        Haze haze = findHaze(sky, probes, true, offset);
        light = light * (1.0 - haze.opacity) + hazeLight(sky, haze) * (1.0 - passed);
    }

    if(scene.fog != uvec2(0u))
    {
        FogData fog = FogData(scene.fog);
        vec4 screen = fog.screenFromWorld * vec4(inWorldPosition, 1.0);
        float range = length(offset);
        vec4 inFront = fogInFront(fog, screen.xy / screen.w * 0.5 + 0.5, offset / max(range, 1e-4), range);
        light = light * (1.0 - inFront.a) + inFront.rgb * (1.0 - passed);
    }

    return light;
}

ScatterPlace findScatterPlace(float roughness)
{
    if(pc.scatterTexture == k_noTexture)
        return ScatterPlace(isPart(k_behindScatter), false);

    vec4 nearestScatter = texelFetch(sampler2D(textures[pc.scatterTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0);
    float order = packDrawOrder(pc.drawOrder & k_orderMask);

    if(order != nearestScatter.a)
        return ScatterPlace(order < nearestScatter.a, false);

    if(packScatter(roughness, 0.0).x < nearestScatter.x * k_ownShare)
        return ScatterPlace(1.0 / gl_FragCoord.w > unpackScatter(nearestScatter.rgb).surfaceDistance * k_behindShare, false);

    return ScatterPlace(false, true);
}

bool isInOtherPart(vec3 view, vec3 normal, float thickness)
{
    if(!isPart(k_fartherWalls | k_nearestWall))
        return false;

    float nearest = loadNearestFace();

    if(isPart(k_nearestWall))
        return gl_FragCoord.z > nearest;

    float nearestCloseness = gl_FragCoord.w + (nearest - gl_FragCoord.z) * pc.closenessScale;
    float gap = distance(inWorldPosition, pc.scene.cameraPosition) * (1.0 - gl_FragCoord.w / nearestCloseness);
    return gap * abs(dot(normal, view)) <= thickness * k_ownBody;
}

vec3 environmentLight(vec3 position, vec3 direction)
{
    SceneData scene = pc.scene;
    ProbeData probes = scene.probes;
    vec3 light = vec3(0.0);

    if(scene.iblTexture != k_noTexture)
        light = sampleSkyRadiance(scene.iblTexture, direction, 0.0) * scene.skyScale;

    if(probes.irradianceTexture != k_noTexture)
    {
        ProbeLight probeLight = sampleProbes(probes, position, direction, -direction, direction, direction, true);
        light = light * (1.0 - probeLight.share) + probeReflection(probes, probeLight, light, 0.0);
    }

    return light + scene.ambientIlluminance / k_pi;
}

void main()
{
    MaterialData material = pc.materials.items[inMaterialIndex];
    MeshSurface mesh = loadMeshSurface();
    Surface surface = mesh.surface;

    Curvature curvature = findCurvature(surface.geometricNormal, inWorldPosition);
    float turnPerPixel = max(length(dFdx(surface.normal)), length(dFdy(surface.normal)));

    Shading shading = makeTranslucentShading(material, surface);

    ScatterPlace place = findScatterPlace(surface.roughness);
    bool isNearestWall = isPart(k_nearestWall);
    bool onlyBackground = isNearestWall && place.isScatter && isPart(k_behindScatter);

    if((place.behind != isPart(k_behindScatter) && !onlyBackground) || isInOtherPart(shading.v, surface.geometricNormal, material.thickness))
        discard;

    vec3 passedOnce = 1.0 - findMirrorShare(shading.f0, shading.roughness, shading.n, shading.v);
    vec3 passed = passedOnce * (1.0 - mesh.opacity);
    vec3 background = vec3(0.0);
    vec3 beside = vec3(0.0);
    vec3 seen = vec3(1.0);

    if(isNearestWall)
    {
        BentRay ray = bendRay(inWorldPosition, shading.v, surface.normal, surface.geometricNormal, curvature, material.refraction, material.thickness);
        passed *= passedOnce;

        if(onlyBackground || !place.isScatter)
        {
            BentBackground bent = findBentBackground(makeBackground(), pc.viewProjection, ray, 2.0 * (material.refraction - 1.0) * turnPerPixel);
            passed = onlyBackground ? vec3(1.0) : passed * tintAlong(material.tint, ray.pathShare * bent.insideShare);
            background = passed * bent.share * bent.color;

            if(bent.share < 1.0)
                beside = passed * (1.0 - bent.share) * environmentLight(ray.exit, ray.direction) * pc.scene.exposure;

            seen = passed * bent.share;
            passed = vec3(0.0);
        }
        else
        {
            passed *= tintAlong(material.tint, ray.pathShare);
            seen = passed;
        }
    }
    else
    {
        passed *= tintOfWall(material);
        seen = passed;
    }

    vec3 light = beside;

    if(!onlyBackground)
    {
        SoftSurface soft = makeSoftSurface(surface, shading);
        shading.diffuseColor *= mesh.opacity;
        soft.diffuse *= mesh.opacity;

        SoftLight softLight = evaluateSoftLight(soft, pc.scene);
        vec4 reflected = findScreenReflection(pc.scene, inWorldPosition, shading.v, surface.normal, surface.geometricNormal, surface.roughness, turnPerPixel);
        light += (evaluateDirectLight(shading, surface, pc.scene, sunShadowOn(surface), gl_FragCoord.xy) + softLight.total - softLight.reflection * reflected.a + mesh.emissive) * pc.scene.exposure;
        light += reflected.rgb * (1.0 - passedOnce);
    }

    outLight = vec4(min(addAirInFront(light, seen) + background, vec3(k_maxColor)), 1.0);
    outPassed = vec4(passed, 1.0);
}
