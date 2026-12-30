#ifndef VLX_ENGINE_ASSETS_MODEL_CACHE_HPP
#define VLX_ENGINE_ASSETS_MODEL_CACHE_HPP

#include "assets/binary_file.hpp"

#include "engine/assets/asset_id.hpp"
#include "engine/assets/model_data.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <unordered_set>

namespace vlx::engine::assets
{
    struct ModelCacheKey
    {
        AssetId id;
        FileStamp source;

        bool operator==(const ModelCacheKey&) const = default;
    };

    class ModelCache
    {
    public:
        explicit ModelCache(const std::filesystem::path& cacheDirectory);

        static std::optional<ModelCacheKey> makeKey(AssetId id, const std::filesystem::path& source);

        bool load(const ModelCacheKey& key, const std::filesystem::path& source, ModelData& out, const std::function<void(float)>& onProgress = {}) const;
        bool save(const ModelCacheKey& key, const std::filesystem::path& source, const ModelData& model) const;
        uint64_t findFileSize(AssetId id) const;
        size_t removeOutdated(const std::unordered_set<AssetId>& existing) const;

        static void writeMesh(BinaryWriter& writer, const PackedMesh& mesh);
        static PackedMesh readMesh(BinaryReader& reader);

        static void writeInstance(BinaryWriter& writer, const MeshInstance& instance);
        static MeshInstance readInstance(BinaryReader& reader);

        static void writeMaterial(BinaryWriter& writer, const MaterialData& material);
        static MaterialData readMaterial(BinaryReader& reader);

    private:
        static void writeKey(BinaryWriter& writer, const ModelCacheKey& key);
        static ModelCacheKey readKey(BinaryReader& reader);

        static bool isComplete(const ModelData& model);
        static bool hasAllTextures(const ModelData& model);

        std::filesystem::path getFile(AssetId id) const;

        std::filesystem::path m_directory;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MODEL_CACHE_HPP
