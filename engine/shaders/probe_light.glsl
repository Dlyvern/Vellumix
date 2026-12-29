#ifndef VLX_PROBE_LIGHT_GLSL
#define VLX_PROBE_LIGHT_GLSL

const uint k_softSide = 8u;
const uint k_sharpSide = 16u;

const uint k_softSkyStart = k_softSide * k_softSide;
const uint k_sharpStart = k_softSkyStart + k_softSide * k_softSide / 4u;
const uint k_sharpSkyStart = k_sharpStart + k_sharpSide * k_sharpSide;

const float k_exponentBias = 15.0;
const float k_mantissaBits = 9.0;
const float k_mantissaSteps = 512.0;
const float k_highestLight = 65408.0;

uint packLight(vec3 light)
{
    vec3 color = clamp(light, vec3(0.0), vec3(k_highestLight));
    float brightest = max(max(color.r, color.g), color.b);
    float exponent = max(-k_exponentBias - 1.0, floor(log2(max(brightest, 1e-9)))) + 1.0 + k_exponentBias;

    if(floor(brightest / exp2(exponent - k_exponentBias - k_mantissaBits) + 0.5) >= k_mantissaSteps)
        exponent += 1.0;

    uvec3 mantissa = uvec3(floor(color / exp2(exponent - k_exponentBias - k_mantissaBits) + 0.5));
    return mantissa.r | (mantissa.g << 9) | (mantissa.b << 18) | (uint(exponent) << 27);
}

vec3 unpackLight(uint bits)
{
    vec3 mantissa = vec3(bits & 0x1FFu, (bits >> 9) & 0x1FFu, (bits >> 18) & 0x1FFu);
    return mantissa * exp2(float(bits >> 27) - k_exponentBias - k_mantissaBits);
}

#endif
