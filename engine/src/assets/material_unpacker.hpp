#ifndef VLX_ENGINE_ASSETS_MATERIAL_UNPACKER_HPP
#define VLX_ENGINE_ASSETS_MATERIAL_UNPACKER_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/created_files.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>

namespace vlx::engine::assets
{
    class MaterialUnpacker
    {
    public:
        MaterialUnpacker(const std::filesystem::path& root, const std::filesystem::path& model, std::filesystem::path folder, const ImportSettings& settings, CreatedFiles& created);

        void skip(const std::filesystem::path& file);
        std::optional<AssetReference> unpack(const MaterialData& material, AlphaMode surface, std::span<const TextureRef> textures);

    private:
        static std::filesystem::path findRealPath(const std::filesystem::path& path);
        static std::string toKey(const std::filesystem::path& file);

        std::filesystem::path chooseFile(const std::string& name);
        MaterialFile makeFile(const MaterialData& material, AlphaMode surface, std::span<const TextureRef> textures);
        AssetReference describeTexture(const std::filesystem::path& texture, bool compressed);
        AssetId getOrCreateId(const std::filesystem::path& asset, bool compressed);

        const std::filesystem::path m_root;
        const std::filesystem::path m_modelFolder;
        const std::filesystem::path m_folder;
        const ImportSettings& m_settings;
        CreatedFiles& m_created;
        std::unordered_set<std::string> m_usedFiles;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MATERIAL_UNPACKER_HPP
