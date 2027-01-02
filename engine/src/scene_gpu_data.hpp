#ifndef VLX_ENGINE_SCENE_GPU_DATA_HPP
#define VLX_ENGINE_SCENE_GPU_DATA_HPP

#include "mesh_gpu_data.hpp"
#include "probe_grids.hpp"
#include "shadow_renderer.hpp"

#include "vellumix/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace vlx::engine
{
    struct SceneGpuData
    {
        math::Vec3 sunDirection{0.0f, 1.0f, 0.0f};
        float exposure{1.0f};
        math::Vec3 sunIlluminance{0.0f};
        uint32_t debugView{0};
        math::Vec3 ambientIlluminance{0.0f};
        uint32_t lightCount{0};
        math::Vec3 cameraPosition{0.0f};
        float clusterSliceScale{0.0f};
        math::Vec3 cameraForward{0.0f, 0.0f, -1.0f};
        float clusterSliceBias{0.0f};
        math::Vec2 clusterTileScale{0.0f};
        uint64_t shadows{0};
        uint64_t lights{0};
        uint64_t lightClusters{0};
        uint64_t lightIndices{0};
        math::Vec2 cloudShadowOrigin{0.0f};
        math::Vec3 skyScale{0.0f};
        uint32_t iblTexture{k_noTexture};
        float cloudShadowScale{0.0f};
        uint32_t cloudShadowTexture{k_noTexture};
        uint64_t probes{0};
        uint64_t probeLights{0};
        uint32_t probeLightCount{0};
        uint32_t occlusionTexture{k_noTexture};
        float textureBias{0.0f};
        uint32_t contactShadowTexture{k_noTexture};
        uint32_t softSunTexture{k_noTexture};
        uint64_t fog{0};
        uint64_t sky{0};
        uint64_t motion{0};
        uint64_t rays{0};
        uint64_t boxValues{0};
        uint32_t decalColorTexture{k_noTexture};
        uint32_t decalSlopeTexture{k_noTexture};
        uint32_t decalRoughnessTexture{k_noTexture};
        float materialTime{0.0f};
        uint32_t decalGlowTexture{k_noTexture};
        GroundGpuData ground;
    };

    static_assert(offsetof(SceneGpuData, clusterTileScale) == 80 && offsetof(SceneGpuData, shadows) == 88 && offsetof(SceneGpuData, lights) == 96 && offsetof(SceneGpuData, cloudShadowOrigin) == 120 && offsetof(SceneGpuData, skyScale) == 128 && offsetof(SceneGpuData, cloudShadowTexture) == 148 && offsetof(SceneGpuData, probes) == 152 && offsetof(SceneGpuData, probeLightCount) == 168 && offsetof(SceneGpuData, occlusionTexture) == 172 && offsetof(SceneGpuData, textureBias) == 176 && offsetof(SceneGpuData, contactShadowTexture) == 180 && offsetof(SceneGpuData, softSunTexture) == 184 && offsetof(SceneGpuData, fog) == 192 && offsetof(SceneGpuData, sky) == 200 && offsetof(SceneGpuData, motion) == 208 && offsetof(SceneGpuData, rays) == 216 && offsetof(SceneGpuData, boxValues) == 224 && offsetof(SceneGpuData, decalColorTexture) == 232 && offsetof(SceneGpuData, decalRoughnessTexture) == 240 && offsetof(SceneGpuData, materialTime) == 244 && offsetof(SceneGpuData, decalGlowTexture) == 248 && offsetof(SceneGpuData, ground) == 252, "SceneGpuData must match the shader SceneData block");

    struct ShadowGpuData
    {
        uint32_t sunTexture{k_noTexture};
        float sunTexelSize{0.0f};
        float normalBias{0.0f};
        float filterRadius{1.0f};
        math::Vec4 cascadeSplits{0.0f};
        math::Vec4 cascadeTexelSizes{0.0f};
        std::array<math::Mat4, ShadowRenderer::k_cascadeCount> cascadeMatrices{};
        uint32_t localTexture{k_noTexture};
        float localTexelSize{0.0f};
        math::Vec2 localTileScale{0.0f};
        uint64_t localTiles{0};
        uint32_t wideSunTexture{k_noTexture};
        float wideSunTexelSize{0.0f};
        math::Mat4 wideSunMatrix{1.0f};
        math::Vec4 cascadeRanges{1.0f};
        math::Vec4 cascadeNearBlockers{0.0f};
        math::Vec4 cascadeWidestRadii{0.0f};
        float sunTangent{0.0f};
        uint32_t fogSunTexture{k_noTexture};
        float fogSunRadius{0.0f};
        float surfaceError{0.0f};
        math::Mat4 fogSunMatrix{1.0f};
    };

    static_assert(offsetof(ShadowGpuData, cascadeSplits) == 16 && offsetof(ShadowGpuData, cascadeMatrices) == 48 && offsetof(ShadowGpuData, localTexture) == 304 && offsetof(ShadowGpuData, localTiles) == 320 && offsetof(ShadowGpuData, wideSunMatrix) == 336 && offsetof(ShadowGpuData, cascadeRanges) == 400 && offsetof(ShadowGpuData, sunTangent) == 448 && offsetof(ShadowGpuData, surfaceError) == 460 && offsetof(ShadowGpuData, fogSunMatrix) == 464, "ShadowGpuData must match the shader ShadowData block");

    struct GridGpuData
    {
        math::IVec3 firstCell{0};
        float spacing{1.0f};
        math::IVec3 count{0};
        uint32_t firstProbe{0};
        math::IVec3 firstSlot{0};
        uint32_t padding{0};
    };

    static_assert(offsetof(GridGpuData, count) == 16 && offsetof(GridGpuData, firstSlot) == 32 && sizeof(GridGpuData) == 48, "GridGpuData must match the shader ProbeGrid struct");

    struct ProbeGpuData
    {
        GridGpuData grids[ProbeGrids::k_maxGrids];
        uint32_t irradianceTexture{k_noTexture};
        uint32_t skyVisibilityTexture{k_noTexture};
        uint32_t distanceTexture{k_noTexture};
        uint32_t reflectionTexture{k_noTexture};
        math::Vec2 irradianceTexel{0.0f};
        math::Vec2 distanceTexel{0.0f};
        math::Vec2 reflectionTexel{0.0f};
        uint32_t reflectionSkyTexture{k_noTexture};
        uint32_t gridCount{0};
        float leakProtection{1.0f};
        uint32_t columnBits{0};
        uint64_t places{0};
    };

    static_assert(offsetof(ProbeGpuData, irradianceTexture) == 96 && offsetof(ProbeGpuData, irradianceTexel) == 112 && offsetof(ProbeGpuData, reflectionSkyTexture) == 136 && offsetof(ProbeGpuData, leakProtection) == 144 && offsetof(ProbeGpuData, places) == 152, "ProbeGpuData must match the shader ProbeData block");
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_GPU_DATA_HPP
