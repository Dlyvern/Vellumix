#ifndef VLX_MATERIAL_BOXES_GLSL
#define VLX_MATERIAL_BOXES_GLSL

struct BoxValue
{
    uint textureIndex;
    float red;
    float green;
    float blue;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer BoxValues
{
    BoxValue items[];
};

BoxValue loadBoxValue(MaterialData material, uint index)
{
    return BoxValues(findBoxValues()).items[material.firstBoxValue + index];
}

float readNumber(BoxValue value)
{
    return value.red;
}

vec3 readColor(BoxValue value)
{
    return vec3(value.red, value.green, value.blue);
}

vec4 readTexture(BoxValue value, vec2 uv)
{
    if(value.textureIndex == k_noTexture)
        return vec4(readColor(value), 1.0);

    return sampleMaterialTexture(value.textureIndex, uv);
}

vec4 readNormalTexture(BoxValue value, vec2 uv)
{
    if(value.textureIndex == k_noTexture)
        return vec4(0.0, 0.0, 1.0, 1.0);

    return vec4(sampleNormalTexture(value.textureIndex, uv), 1.0);
}

MaterialInputs makePlainInputs(MaterialData material)
{
    MaterialInputs inputs;
    inputs.baseColor = material.baseColorFactor.rgb;
    inputs.normal = vec3(0.0, 0.0, 1.0);
    inputs.hasNormal = false;
    inputs.roughness = material.roughness;
    inputs.metallic = material.metallic;
    inputs.occlusion = 1.0;
    inputs.emissive = material.emissive;
    inputs.subsurface = material.subsurfaceColor * material.subsurface;
    inputs.opacity = material.opacity;

    return inputs;
}

float limitNumber(float value, float largest)
{
    return isnan(value) ? 0.0 : clamp(value, 0.0, largest);
}

vec3 limitColor(vec3 color, float largest)
{
    return vec3(limitNumber(color.r, largest), limitNumber(color.g, largest), limitNumber(color.b, largest));
}

float mixBoxes(float a, float b, float amount)
{
    return mix(a, b, limitNumber(amount, 1.0));
}

vec3 mixBoxes(vec3 a, vec3 b, float amount)
{
    return mix(a, b, limitNumber(amount, 1.0));
}

MaterialInputs limitInputs(MaterialInputs inputs)
{
    const float k_smallestNormal = 1e-4;
    const float k_largestNormal = 1e4;

    float normalLength = length(inputs.normal);

    if(!(normalLength > k_smallestNormal && normalLength < k_largestNormal))
        inputs.hasNormal = false;

    inputs.baseColor = limitColor(inputs.baseColor, 1.0);
    inputs.roughness = limitNumber(inputs.roughness, 1.0);
    inputs.metallic = limitNumber(inputs.metallic, 1.0);
    inputs.occlusion = limitNumber(inputs.occlusion, 1.0);
    inputs.emissive = limitColor(inputs.emissive, findBrightestGlow());
    inputs.subsurface = limitColor(inputs.subsurface, 1.0);
    inputs.opacity = limitNumber(inputs.opacity, 1.0);

    return inputs;
}

#endif
