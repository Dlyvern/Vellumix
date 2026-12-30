#ifndef VLX_BINDLESS_GLSL
#define VLX_BINDLESS_GLSL

layout(set = 0, binding = 0) uniform texture2D textures[];
layout(set = 0, binding = 1) uniform sampler samplers[];
layout(set = 0, binding = 1) uniform samplerShadow compareSamplers[];

const uint k_samplerLinearRepeat = 0u;
const uint k_samplerLinearClamp = 1u;
const uint k_samplerNearestClamp = 2u;
const uint k_samplerDepthCompare = 3u;
const uint k_samplerLinearRepeatSideways = 4u;
const uint k_samplerLinearRepeatUpDown = 5u;

const uint k_noTexture = 0xFFFFFFFFu;

#endif
