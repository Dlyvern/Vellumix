#ifndef VLX_GROUND_GLSL
#define VLX_GROUND_GLSL

#include "ground_data.glsl"
#include "ground_steps.glsl"
#include "material_inputs.glsl"
#include "normal_map.glsl"

struct GroundSide
{
    vec2 uv;
    vec2 stepX;
    vec2 stepY;
};

struct GroundPixel
{
    GroundSide sides[3];
    vec3 shares;
    vec3 normal;
    vec3 placeStepX;
    vec3 placeStepY;
};

GroundSide makeGroundSide(vec2 uv)
{
    return GroundSide(uv, dFdx(uv), dFdy(uv));
}

vec3 findSideShares(vec3 normal)
{
    const float k_smallestShare = 0.02;

    vec3 shares = normal * normal;
    shares *= shares;
    shares *= shares;
    shares = max(shares / (shares.x + shares.y + shares.z) - k_smallestShare, vec3(0.0));

    return shares / (shares.x + shares.y + shares.z);
}

GroundPixel makeGroundPixel(vec3 place, vec3 normal, vec2 uv, float uvPerMetre)
{
    GroundPixel pixel;
    pixel.sides[0] = makeGroundSide(vec2(place.z, -place.y) * uvPerMetre);
    pixel.sides[1] = makeGroundSide(uv);
    pixel.sides[2] = makeGroundSide(vec2(place.x, -place.y) * uvPerMetre);
    pixel.shares = findSideShares(normal);
    pixel.normal = normal;
    pixel.placeStepX = dFdx(place);
    pixel.placeStepY = dFdy(place);
    return pixel;
}

void addGroundInputs(inout MaterialInputs mixed, MaterialInputs inputs, float share)
{
    mixed.baseColor += inputs.baseColor * share;
    mixed.normal += inputs.normal * share;
    mixed.roughness += inputs.roughness * share;
    mixed.metallic += inputs.metallic * share;
    mixed.occlusion += inputs.occlusion * share;
    mixed.emissive += inputs.emissive * share;
    mixed.subsurface += inputs.subsurface * share;
    mixed.opacity += inputs.opacity * share;
    mixed.alpha += inputs.alpha * share;
}

void addGroundMaterial(inout MaterialInputs mixed, GroundPixel pixel, MaterialData material, bool isSteepMaterial, float share)
{
    for(int i = 0; i < 3; ++i)
    {
        if(pixel.shares[i] <= 0.0)
            continue;

        GroundSide side = pixel.sides[i];
        MaterialInputs inputs;
        setGroundSteps(side.stepX * material.repeat, side.stepY * material.repeat);

        if(isSteepMaterial)
        {
            inputs = loadPlainInputs(material, side.uv * material.repeat);
            inputs.subsurface = vec3(0.0);
        }
        else
        {
            inputs = loadMaterialInputs(material, side.uv * material.repeat);
        }

        inputs.normal = inputs.hasNormal ? applyNormalMap(pixel.normal, inputs.normal, pixel.placeStepX, pixel.placeStepY, side.stepX, side.stepY) : pixel.normal;
        addGroundInputs(mixed, inputs, share * pixel.shares[i]);
    }
}

float findSteepShare(GroundData ground, float upwards)
{
    return ground.steepMaterial == k_noTexture ? 0.0 : 1.0 - smoothstep(ground.steepCosine, ground.gentleCosine, upwards);
}

MaterialInputs loadGroundInputs(Materials materials, uint materialIndex, GroundData ground, vec3 place, vec3 normal, vec2 uv)
{
    GroundPixel pixel = makeGroundPixel(place, normal, uv, ground.uvPerMetre);
    float steepShare = findSteepShare(ground, abs(normal.y));

    MaterialInputs mixed;
    mixed.baseColor = vec3(0.0);
    mixed.normal = vec3(0.0);
    mixed.hasNormal = false;
    mixed.roughness = 0.0;
    mixed.metallic = 0.0;
    mixed.occlusion = 0.0;
    mixed.emissive = vec3(0.0);
    mixed.subsurface = vec3(0.0);
    mixed.opacity = 0.0;
    mixed.alpha = 0.0;

    if(steepShare < 1.0)
        addGroundMaterial(mixed, pixel, materials.items[materialIndex], false, 1.0 - steepShare);

    if(steepShare > 0.0)
        addGroundMaterial(mixed, pixel, materials.items[ground.steepMaterial], true, steepShare);

    mixed.normal = dot(mixed.normal, mixed.normal) > 0.0 ? normalize(mixed.normal) : normal;
    return mixed;
}

#endif
