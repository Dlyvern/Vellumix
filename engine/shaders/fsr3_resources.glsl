#ifndef VLX_FSR3_RESOURCES_GLSL
#define VLX_FSR3_RESOURCES_GLSL

#define FFX_GPU 1
#define FFX_GLSL 1
#define FFX_HALF 0
#define FFX_PREFER_WAVE64
#define FFX_SPD_NO_WAVE_OPERATIONS 1

#define FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT 1
#define FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS 1
#define FFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS 0
#define FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH 0
#define FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING 0
#define FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE 0
#define FFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE 2

#include "ffx_core.h"

#include "bindless.glsl"
#include "bindless_images.glsl"

layout(set = 0, binding = 0) uniform utexture2D uintTextures[];

const uint k_changeLevels = 3u;

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer UpscalerData
{
    ivec2 renderSize;
    ivec2 upscaleSize;
    vec2 projectionDepth;
    vec2 jitter;
    vec2 previousJitter;
    float jitterCount;
    float exposureChange;
    float frameIndex;
    float sharpening;
    uint colorTexture;
    uint depthTexture;
    uint motionTexture;
    uint dilatedMotionTexture;
    uint dilatedDepthTexture;
    uint reconstructedDepthTexture;
    uint intermediateTexture;
    uint lumaTexture;
    uint previousLumaTexture;
    uint lumaHistoryTexture;
    uint previousLumaHistoryTexture;
    uint accumulationTexture;
    uint previousAccumulationTexture;
    uint reactiveMasksTexture;
    uint shadingChangeTexture;
    uint farthestDepthTexture;
    uint changeTextures[k_changeLevels];
    uint newLocksTexture;
    uint historyTexture;
    uint previousHistoryTexture;
    uint outputTexture;
    uint doubtTexture;
};

layout(push_constant) uniform PushConstants
{
    UpscalerData upscaler;
} pc;

vec4 loadTexel(uint index, ivec2 pixel)
{
    return texelFetch(textures[index], pixel, 0);
}

vec4 loadTexelOrZero(uint index, ivec2 pixel)
{
    if(any(lessThan(pixel, ivec2(0))) || any(greaterThanEqual(pixel, pc.upscaler.renderSize)))
        return vec4(0.0);

    return loadTexel(index, pixel);
}

vec4 sampleLinear(uint index, vec2 uv)
{
    return textureLod(sampler2D(textures[index], samplers[k_samplerLinearClamp]), uv, 0.0);
}

ivec2 RenderSize()
{
    return pc.upscaler.renderSize;
}

ivec2 PreviousFrameRenderSize()
{
    return pc.upscaler.renderSize;
}

ivec2 MaxRenderSize()
{
    return pc.upscaler.renderSize;
}

ivec2 UpscaleSize()
{
    return pc.upscaler.upscaleSize;
}

ivec2 PreviousFrameUpscaleSize()
{
    return pc.upscaler.upscaleSize;
}

vec2 Jitter()
{
    return pc.upscaler.jitter;
}

vec2 PreviousFrameJitter()
{
    return pc.upscaler.previousJitter;
}

vec4 DeviceToViewSpaceTransformFactors()
{
    return vec4(-pc.upscaler.projectionDepth.x, pc.upscaler.projectionDepth.y, 0.0, 0.0);
}

vec2 DownscaleFactor()
{
    return vec2(pc.upscaler.renderSize) / vec2(pc.upscaler.upscaleSize);
}

float JitterSequenceLength()
{
    return pc.upscaler.jitterCount;
}

float DeltaTime()
{
    return 0.0;
}

float DeltaPreExposure()
{
    return pc.upscaler.exposureChange;
}

float Exposure()
{
    return 1.0;
}

float ViewSpaceToMetersFactor()
{
    return 1.0;
}

float FrameIndex()
{
    return pc.upscaler.frameIndex;
}

float VelocityFactor()
{
    return 1.0;
}

float AccumulationAddedPerFrame()
{
    return 1.0 / 3.0;
}

float MinDisocclusionAccumulation()
{
    return -1.0 / 3.0;
}

uvec4 RCASConfig()
{
    return uvec4(floatBitsToUint(pc.upscaler.sharpening), 0u, 0u, 0u);
}

uint NumWorkGroups()
{
    return 1u;
}

uvec2 WorkGroupOffset()
{
    return uvec2(0u);
}

void SPD_IncreaseAtomicCounter(inout uint counter)
{
    counter = 0u;
}

void SPD_ResetAtomicCounter()
{
}

vec4 LoadFrameInfo()
{
    return vec4(0.0);
}

void StoreFrameInfo(vec4 info)
{
}

vec2 RWLoadPyramid(ivec2 pixel, uint level)
{
    return vec2(0.0);
}

void StorePyramid(ivec2 pixel, vec2 value, uint level)
{
    if(level < k_changeLevels)
        imageStore(imagesRg16f[pc.upscaler.changeTextures[level]], pixel, vec4(value, 0.0, 0.0));
}

ivec2 GetSPDMipDimensions(uint level)
{
    return textureSize(textures[pc.upscaler.changeTextures[level]], 0);
}

vec2 SampleSPDMipLevel(vec2 uv, uint level)
{
    return sampleLinear(pc.upscaler.changeTextures[level], uv).rg;
}

float LoadInputDepth(ivec2 pixel)
{
    return loadTexelOrZero(pc.upscaler.depthTexture, pixel).r;
}

vec3 LoadInputColor(ivec2 pixel)
{
    return loadTexel(pc.upscaler.colorTexture, pixel).rgb;
}

vec2 LoadInputMotionVector(ivec2 pixel)
{
    return -loadTexel(pc.upscaler.motionTexture, pixel).xy;
}

float LoadReactiveMask(ivec2 pixel)
{
    return 0.0;
}

ivec2 GetTransparencyAndCompositionMaskResourceDimensions()
{
    return pc.upscaler.renderSize;
}

float SampleTransparencyAndCompositionMask(vec2 uv)
{
    return pc.upscaler.doubtTexture != k_noTexture ? textureLod(sampler2D(textures[pc.upscaler.doubtTexture], samplers[k_samplerLinearClamp]), uv, 0.0).r : 0.0;
}

float SampleLanczos2Weight(float x)
{
    return 0.0;
}

float LoadDilatedDepth(ivec2 pixel)
{
    return loadTexelOrZero(pc.upscaler.dilatedDepthTexture, pixel).r;
}

void StoreDilatedDepth(ivec2 pixel, float depth)
{
    imageStore(imagesR32f[pc.upscaler.dilatedDepthTexture], pixel, vec4(depth, 0.0, 0.0, 0.0));
}

vec2 LoadDilatedMotionVector(ivec2 pixel)
{
    return loadTexelOrZero(pc.upscaler.dilatedMotionTexture, pixel).xy;
}

void StoreDilatedMotionVector(ivec2 pixel, vec2 motion)
{
    imageStore(imagesRg16f[pc.upscaler.dilatedMotionTexture], pixel, vec4(motion, 0.0, 0.0));
}

float LoadReconstructedPrevDepth(ivec2 pixel)
{
    return uintBitsToFloat(texelFetch(uintTextures[pc.upscaler.reconstructedDepthTexture], pixel, 0).r);
}

void StoreReconstructedDepth(ivec2 pixel, float depth)
{
    imageAtomicMin(imagesR32ui[pc.upscaler.reconstructedDepthTexture], pixel, floatBitsToUint(depth));
}

float LoadFarthestDepth(ivec2 pixel)
{
    return loadTexel(pc.upscaler.intermediateTexture, pixel).r;
}

void StoreFarthestDepth(ivec2 pixel, float depth)
{
    imageStore(imagesR16f[pc.upscaler.intermediateTexture], pixel, vec4(depth, 0.0, 0.0, 0.0));
}

ivec2 GetFarthestDepthMip1ResourceDimensions()
{
    return textureSize(textures[pc.upscaler.farthestDepthTexture], 0);
}

float SampleFarthestDepthMip1(vec2 uv)
{
    return sampleLinear(pc.upscaler.farthestDepthTexture, uv).r;
}

void StoreFarthestDepthMip1(ivec2 pixel, float depth)
{
    imageStore(imagesR16f[pc.upscaler.farthestDepthTexture], pixel, vec4(depth, 0.0, 0.0, 0.0));
}

float LoadCurrentLuma(ivec2 pixel)
{
    return loadTexel(pc.upscaler.lumaTexture, pixel).r;
}

float SampleCurrentLuma(vec2 uv)
{
    return sampleLinear(pc.upscaler.lumaTexture, uv).r;
}

void StoreCurrentLuma(ivec2 pixel, float luma)
{
    imageStore(imagesR16f[pc.upscaler.lumaTexture], pixel, vec4(luma, 0.0, 0.0, 0.0));
}

float LoadPreviousLuma(ivec2 pixel)
{
    return loadTexel(pc.upscaler.previousLumaTexture, pixel).r;
}

vec4 SampleLumaHistory(vec2 uv)
{
    return sampleLinear(pc.upscaler.previousLumaHistoryTexture, uv);
}

void StoreLumaHistory(ivec2 pixel, vec4 history)
{
    imageStore(imagesRgba16f[pc.upscaler.lumaHistoryTexture], pixel, history);
}

float SampleLumaInstability(vec2 uv)
{
    return sampleLinear(pc.upscaler.intermediateTexture, uv).r;
}

void StoreLumaInstability(ivec2 pixel, float instability)
{
    imageStore(imagesR16f[pc.upscaler.intermediateTexture], pixel, vec4(instability, 0.0, 0.0, 0.0));
}

float SampleShadingChange(vec2 uv)
{
    return sampleLinear(pc.upscaler.shadingChangeTexture, uv).r;
}

void StoreShadingChange(ivec2 pixel, float change)
{
    imageStore(imagesR8[pc.upscaler.shadingChangeTexture], pixel, vec4(change, 0.0, 0.0, 0.0));
}

float SampleAccumulation(vec2 uv)
{
    return sampleLinear(pc.upscaler.previousAccumulationTexture, uv).r;
}

void StoreAccumulation(ivec2 pixel, float accumulation)
{
    imageStore(imagesR8[pc.upscaler.accumulationTexture], pixel, vec4(accumulation, 0.0, 0.0, 0.0));
}

vec4 SampleDilatedReactiveMasks(vec2 uv)
{
    return sampleLinear(pc.upscaler.reactiveMasksTexture, uv);
}

void StoreDilatedReactiveMasks(ivec2 pixel, vec4 masks)
{
    imageStore(imagesRgba8[pc.upscaler.reactiveMasksTexture], pixel, masks);
}

float LoadRwNewLocks(ivec2 pixel)
{
    return imageLoad(imagesR8[pc.upscaler.newLocksTexture], pixel).r;
}

void StoreNewLocks(ivec2 pixel, float lock)
{
    imageStore(imagesR8[pc.upscaler.newLocksTexture], pixel, vec4(lock, 0.0, 0.0, 0.0));
}

vec4 LoadHistory(ivec2 pixel)
{
    return loadTexel(pc.upscaler.previousHistoryTexture, pixel);
}

void StoreInternalColorAndWeight(ivec2 pixel, vec4 colorAndLock)
{
    imageStore(imagesRgba16f[pc.upscaler.historyTexture], pixel, colorAndLock);
}

vec4 LoadRCAS_Input(ivec2 pixel)
{
    return loadTexel(pc.upscaler.historyTexture, clamp(pixel, ivec2(0), pc.upscaler.upscaleSize - 1));
}

#endif
