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
#include <string>
#include <unordered_set>
#include <vector>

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
        static uint32_t getFormatVersion();

        bool load(const ModelCacheKey& key, const std::filesystem::path& source, ModelData& out, const std::function<void(float)>& onProgress = {}) const;
        bool save(const ModelCacheKey& key, const std::filesystem::path& source, const ModelData& model) const;
        bool loadMaterials(const ModelCacheKey& key, const std::filesystem::path& source, ModelData& out) const;
        std::optional<std::vector<std::string>> readMeshes(const ModelCacheKey& key, const std::function<bool(const PackedMesh&)>& onMesh) const;
        uint64_t findFileSize(AssetId id) const;
        size_t removeOutdated(const std::unordered_set<AssetId>& existing) const;

        static void writeMesh(BinaryWriter& writer, const PackedMesh& mesh);
        static PackedMesh readMesh(BinaryReader& reader);
        static void skipMesh(BinaryReader& reader);
        static bool isComplete(const PackedMesh& mesh);

        static void writeInstance(BinaryWriter& writer, const MeshInstance& instance);
        static MeshInstance readInstance(BinaryReader& reader);

        static void writeMaterial(BinaryWriter& writer, const MaterialData& material);
        static MaterialData readMaterial(BinaryReader& reader);

    private:
        static void writeKey(BinaryWriter& writer, const ModelCacheKey& key);
        static ModelCacheKey readKey(BinaryReader& reader);
        static bool hasKey(BinaryReader& reader, const ModelCacheKey& key);

        static void readTextures(BinaryReader& reader, const std::filesystem::path& source, ModelData& model);
        static void readMaterials(BinaryReader& reader, ModelData& model);

        static bool isComplete(const ModelData& model);
        static bool hasAllTextures(const ModelData& model);

        std::filesystem::path getFile(AssetId id) const;

        std::filesystem::path m_directory;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MODEL_CACHE_HPP
