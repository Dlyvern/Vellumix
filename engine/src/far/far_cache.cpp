#include "far/far_cache.hpp"

#include "assets/model_cache.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace vlx::engine
{
    static constexpr uint32_t k_magic = 0x46584C56;
    static constexpr uint32_t k_formatVersion = 1;
    static constexpr std::string_view k_folder = "cells";
    static constexpr std::string_view k_extension = ".vlxfar";

    FarCache::FarCache(const std::filesystem::path& cacheDirectory, assets::AssetId scene) : m_folder(cacheDirectory / k_folder / scene.toString())
    {

    }

    bool FarCache::isCurrent(const CellPlace& place, uint64_t key) const
    {
        assets::BinaryReader reader(getFile(place));
        const bool isKnown = reader.read<uint32_t>() == k_magic && reader.read<uint32_t>() == k_formatVersion && reader.read<uint32_t>() == sizeof(assets::PackedVertex);
        return isKnown && reader.read<uint64_t>() == key && reader.isGood();
    }

    bool FarCache::save(const CellPlace& place, uint64_t key, const FarVersion& version) const
    {
        assets::BinaryWriter writer(getFile(place));
        writer.write(k_magic);
        writer.write(k_formatVersion);
        writer.write(static_cast<uint32_t>(sizeof(assets::PackedVertex)));
        writer.write(key);
        assets::ModelCache::writeMesh(writer, version.mesh);
        writer.writeCount(version.materials.size());

        for(const FarMaterial& material : version.materials)
        {
            writer.write(material.model.value);
            writer.writeText(material.name);
            writer.write(material.file.value);
        }

        return writer.finish();
    }

    std::optional<FarVersion> FarCache::load(const CellPlace& place) const
    {
        const std::filesystem::path file = getFile(place);
        std::error_code error;

        if(!std::filesystem::exists(file, error))
            return std::nullopt;

        {
            assets::BinaryReader reader(file);

            if(std::optional<FarVersion> version = read(reader))
                return version;
        }

        VLX_WARN("The far version of the area {} is damaged and gets made again: {}", place.getName(), core::toUtf8(file));
        std::filesystem::remove(file, error);
        return std::nullopt;
    }

    std::optional<FarVersion> FarCache::read(std::span<const std::byte> bytes)
    {
        assets::BinaryReader reader(bytes);
        return read(reader);
    }

    std::optional<FarVersion> FarCache::read(assets::BinaryReader& reader)
    {
        if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion || reader.read<uint32_t>() != sizeof(assets::PackedVertex))
            return std::nullopt;

        reader.read<uint64_t>();

        FarVersion version;
        version.mesh = assets::ModelCache::readMesh(reader);
        const size_t materialCount = reader.readCount(1);

        for(size_t i = 0; i < materialCount && reader.isGood(); ++i)
        {
            FarMaterial& material = version.materials.emplace_back();
            material.model.value = reader.read<uint64_t>();
            material.name = reader.readText();
            material.file.value = reader.read<uint64_t>();
        }

        const bool isComplete = reader.finish() && assets::ModelCache::isComplete(version.mesh);
        const bool hasMaterials = std::ranges::all_of(version.mesh.parts, [&version](const assets::MeshPart& part) { return part.materialIndex < version.materials.size(); });
        return isComplete && hasMaterials ? std::optional(std::move(version)) : std::nullopt;
    }

    size_t FarCache::removeOthers(const std::map<CellPlace, CellInfo>& cells) const
    {
        return assets::removeOutdatedFiles(m_folder, [&cells](const std::filesystem::path& file)
        {
            const std::optional<CellPlace> place = CellPlace::fromName(core::toUtf8(file.stem()));
            return file.extension() == k_extension && (!place || !cells.contains(*place));
        });
    }

    size_t FarCache::removeOutdated(const std::filesystem::path& cacheDirectory, const std::unordered_set<assets::AssetId>& existing)
    {
        std::vector<std::filesystem::path> outdated;
        std::error_code error;

        for(std::filesystem::directory_iterator folder(cacheDirectory / k_folder, error), end; !error && folder != end; folder.increment(error))
        {
            const std::optional<assets::AssetId> scene = assets::AssetId::fromString(core::toUtf8(folder->path().filename()));

            if(scene && folder->is_directory() && !existing.contains(*scene))
                outdated.push_back(folder->path());
        }

        size_t removed = 0;

        for(const std::filesystem::path& folder : outdated)
        {
            const uintmax_t count = std::filesystem::remove_all(folder, error);
            removed += error ? 0 : static_cast<size_t>(count);
        }

        return removed;
    }

    const std::filesystem::path& FarCache::getFolder() const
    {
        return m_folder;
    }

    std::filesystem::path FarCache::getFile(const CellPlace& place) const
    {
        return m_folder / (place.getName() + std::string(k_extension));
    }
} //namespace vlx::engine
