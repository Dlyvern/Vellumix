#ifndef VLX_ENGINE_MATERIAL_PREVIEW_HPP
#define VLX_ENGINE_MATERIAL_PREVIEW_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/model_loader.hpp"
#include "engine/tonemapper.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/math.hpp"

#include <memory>

namespace vlx::engine
{
    class ModelTextures;

    struct PreviewLight
    {
        float direction{-40.0f};
        float height{45.0f};
        float strength{1.0f};

        math::Vec3 getDirection() const;

        bool operator==(const PreviewLight&) const = default;
    };

    struct PreviewLook
    {
        PreviewLight light;
        float emissiveStrength{1.0f};
        TonemapCurve curve{TonemapCurve::AgX};

        bool operator==(const PreviewLook&) const = default;
    };

    class MaterialPreview
    {
    public:
        MaterialPreview(gpu::Device& device, core::ThreadPool& threadPool, const assets::AssetDatabase& database);
        ~MaterialPreview();
        MaterialPreview(const MaterialPreview&) = delete;
        MaterialPreview& operator=(const MaterialPreview&) = delete;

        void open(const assets::MaterialFile& material);
        void setMaterial(const assets::MaterialFile& material);
        void setLook(const PreviewLook& look);
        void setSize(gpu::Extent2D size);

        void update();

        const gpu::Texture* getPicture() const;
        gpu::Extent2D getPictureSize() const;

    private:
        friend class MaterialPreviewRenderer;

        gpu::Device& m_device;
        core::ThreadPool& m_threadPool;
        const assets::AssetDatabase& m_database;

        AssetStore m_assets;
        Model m_model;
        std::unique_ptr<ModelTextures> m_textures;
        PreviewLook m_look;
        gpu::Extent2D m_size;
        bool m_isOutdated{true};

        std::unique_ptr<gpu::Texture> m_picture;
        gpu::Extent2D m_pictureSize;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MATERIAL_PREVIEW_HPP
