#include "assets/model_cache.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr uint32_t k_magic = 0x4D584C56;
        constexpr uint32_t k_formatVersion = 7;
        constexpr std::string_view k_folder = "models";
        constexpr std::string_view k_extension = ".vlxmodel";
    } //namespace

    ModelCache::ModelCache(const std::filesystem::path& cacheDirectory) : m_directory(cacheDirectory / k_folder)
    {

    }

    std::optional<ModelCacheKey> ModelCache::makeKey(AssetId id, const std::filesystem::path& source)
    {
        const std::optional<FileStamp> stamp = readFileStamp(source);

        if(!id.isValid() || !stamp)
            return std::nullopt;

        return ModelCacheKey{id, *stamp};
    }

    uint32_t ModelCache::getFormatVersion()
    {
        return k_formatVersion;
    }

    bool ModelCache::load(const ModelCacheKey& key, const std::filesystem::path& source, ModelData& out, const std::function<void(float)>& onProgress) const
    {
        const auto start = std::chrono::steady_clock::now();
        const std::filesystem::path file = getFile(key.id);

        std::error_code error;

        if(!std::filesystem::exists(file, error))
            return false;

        BinaryReader reader(file);

        if(!hasKey(reader, key))
            return false;

        ModelData model;

        const size_t meshCount = reader.readCount(1);

        for(size_t i = 0; i < meshCount && reader.isGood(); ++i)
        {
            model.packedMeshes.push_back(readMesh(reader));

            if(onProgress)
                onProgress(reader.getReadShare());
        }

        const size_t instanceCount = reader.readCount(1);

        for(size_t i = 0; i < instanceCount && reader.isGood(); ++i)
            model.instances.push_back(readInstance(reader));

        readTextures(reader, source, model);
        readMaterials(reader, model);

        if(!reader.finish() || !isComplete(model))
        {
            VLX_WARN("Import cache of {} is damaged, importing it again: {}", core::toUtf8(source.filename()), core::toUtf8(file));
            return false;
        }

        if(!hasAllTextures(model))
            return false;

        model.loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        out = std::move(model);
        return true;
    }

    bool ModelCache::loadMaterials(const ModelCacheKey& key, const std::filesystem::path& source, ModelData& out) const
    {
        BinaryReader reader(getFile(key.id));

        if(!hasKey(reader, key))
            return false;

        const size_t meshCount = reader.readCount(1);

        for(size_t i = 0; i < meshCount && reader.isGood(); ++i)
            skipMesh(reader);

        const size_t instanceCount = reader.readCount(1);

        for(size_t i = 0; i < instanceCount && reader.isGood(); ++i)
            readInstance(reader);

        ModelData model;
        readTextures(reader, source, model);
        readMaterials(reader, model);

        if(!reader.isGood() || !hasAllTextures(model))
            return false;

        out = std::move(model);
        return true;
    }

    bool ModelCache::save(const ModelCacheKey& key, const std::filesystem::path& source, const ModelData& model) const
    {
        if(!hasAllTextures(model))
            return false;

        const std::filesystem::path file = getFile(key.id);

        BinaryWriter writer(file);
        writer.write(k_magic);
        writer.write(k_formatVersion);
        writer.write(static_cast<uint32_t>(sizeof(PackedVertex)));
        writeKey(writer, key);

        writer.writeCount(model.packedMeshes.size());

        for(const PackedMesh& mesh : model.packedMeshes)
            writeMesh(writer, mesh);

        writer.writeCount(model.instances.size());

        for(const MeshInstance& instance : model.instances)
            writeInstance(writer, instance);

        std::error_code error;
        const std::filesystem::path folder = std::filesystem::absolute(source, error).parent_path();

        writer.writeCount(model.texturesData.size());

        for(const TextureRef& texture : model.texturesData)
        {
            const std::filesystem::path path = std::filesystem::absolute(texture.path, error);
            const std::filesystem::path relative = path.lexically_relative(folder);

            writer.writeText(core::toUtf8(relative.empty() ? path : relative));
            writer.write(static_cast<uint8_t>(texture.srgb));
        }

        writer.writeCount(model.materialsData.size());

        for(const MaterialData& material : model.materialsData)
            writeMaterial(writer, material);

        if(!writer.finish())
        {
            VLX_WARN("Failed to save {} in the import cache: {}", core::toUtf8(source.filename()), core::toUtf8(file));
            return false;
        }

        VLX_INFO("Saved {} in the import cache: {:.1f} MB", core::toUtf8(source.filename()), std::filesystem::file_size(file, error) / (1024.0 * 1024.0));
        return true;
    }

    std::optional<std::vector<std::string>> ModelCache::readMeshes(const ModelCacheKey& key, const std::function<bool(const PackedMesh&)>& onMesh) const
    {
        BinaryReader reader(getFile(key.id));

        if(!hasKey(reader, key))
            return std::nullopt;

        const size_t meshCount = reader.readCount(1);

        for(size_t i = 0; i < meshCount; ++i)
        {
            const PackedMesh mesh = readMesh(reader);

            if(!reader.isGood() || !isComplete(mesh) || !onMesh(mesh))
                return std::nullopt;
        }

        const size_t instanceCount = reader.readCount(1);

        for(size_t i = 0; i < instanceCount && reader.isGood(); ++i)
            readInstance(reader);

        const size_t textureCount = reader.readCount(1);

        for(size_t i = 0; i < textureCount && reader.isGood(); ++i)
        {
            reader.readText();
            reader.read<uint8_t>();
        }

        std::vector<std::string> materials;
        const size_t materialCount = reader.readCount(1);

        for(size_t i = 0; i < materialCount && reader.isGood(); ++i)
            materials.push_back(readMaterial(reader).name);

        return reader.finish() ? std::optional(std::move(materials)) : std::nullopt;
    }

    uint64_t ModelCache::findFileSize(AssetId id) const
    {
        std::error_code error;
        const uintmax_t size = std::filesystem::file_size(getFile(id), error);
        return error ? 0 : size;
    }

    size_t ModelCache::removeOutdated(const std::unordered_set<AssetId>& existing) const
    {
        return removeOutdatedFiles(m_directory, [&existing](const std::filesystem::path& file)
        {
            if(file.extension() != k_extension)
                return false;

            const std::optional<AssetId> id = AssetId::fromString(core::toUtf8(file.stem()));
            return id && !existing.contains(*id);
        });
    }

    void ModelCache::writeKey(BinaryWriter& writer, const ModelCacheKey& key)
    {
        writer.write(key.id.value);
        writer.write(key.source);
    }

    ModelCacheKey ModelCache::readKey(BinaryReader& reader)
    {
        ModelCacheKey key;
        key.id.value = reader.read<uint64_t>();
        key.source = reader.read<FileStamp>();
        return key;
    }

    bool ModelCache::hasKey(BinaryReader& reader, const ModelCacheKey& key)
    {
        if(reader.read<uint32_t>() != k_magic || reader.read<uint32_t>() != k_formatVersion || reader.read<uint32_t>() != sizeof(PackedVertex))
            return false;

        return readKey(reader) == key;
    }

    void ModelCache::writeMesh(BinaryWriter& writer, const PackedMesh& mesh)
    {
        writer.writeText(mesh.name);
        writer.write(mesh.grid);
        writer.write(mesh.bounds);
        writer.write(static_cast<uint8_t>(mesh.hasShortIndices));
        writer.writeArray(std::span<const PackedVertex>(mesh.vertices));
        writer.writeArray(std::span<const uint32_t>(mesh.indexWords));
        writer.writeArray(std::span<const TriangleGroup>(mesh.groups));
        writer.writeCount(mesh.parts.size());

        for(const MeshPart& part : mesh.parts)
        {
            writer.write(part.indexOffset);
            writer.write(part.indexCount);
            writer.write(part.materialIndex);
            writer.write(part.textureDensity);
            writer.write(part.groups);
            writer.writeArray(std::span<const MeshLevel>(part.levels));
        }
    }

    PackedMesh ModelCache::readMesh(BinaryReader& reader)
    {
        PackedMesh mesh;
        mesh.name = reader.readText();
        mesh.grid = reader.read<VertexGrid>();
        mesh.bounds = reader.read<math::AABB>();
        mesh.hasShortIndices = reader.read<uint8_t>() != 0;
        mesh.vertices = reader.readArray<PackedVertex>();
        mesh.indexWords = reader.readArray<uint32_t>();
        mesh.groups = reader.readArray<TriangleGroup>();

        const size_t partCount = reader.readCount(1);

        for(size_t i = 0; i < partCount && reader.isGood(); ++i)
        {
            MeshPart& part = mesh.parts.emplace_back();
            part.indexOffset = reader.read<uint32_t>();
            part.indexCount = reader.read<uint32_t>();
            part.materialIndex = reader.read<uint32_t>();
            part.textureDensity = reader.read<float>();
            part.groups = reader.read<GroupRange>();
            part.levels = reader.readArray<MeshLevel>();
        }

        return mesh;
    }

    void ModelCache::skipMesh(BinaryReader& reader)
    {
        const auto skipArray = [&reader](size_t elementSize) { reader.skip(reader.readCount(elementSize) * elementSize); };

        reader.readText();
        reader.skip(sizeof(VertexGrid) + sizeof(math::AABB) + sizeof(uint8_t));
        skipArray(sizeof(PackedVertex));
        skipArray(sizeof(uint32_t));
        skipArray(sizeof(TriangleGroup));

        const size_t partCount = reader.readCount(1);

        for(size_t i = 0; i < partCount && reader.isGood(); ++i)
        {
            reader.skip(3 * sizeof(uint32_t) + sizeof(float) + sizeof(GroupRange));
            skipArray(sizeof(MeshLevel));
        }
    }

    void ModelCache::writeInstance(BinaryWriter& writer, const MeshInstance& instance)
    {
        writer.writeText(instance.name);
        writer.write(instance.meshIndex);
        writer.write(instance.position);
        writer.write(instance.rotation);
        writer.write(instance.scale);
    }

    MeshInstance ModelCache::readInstance(BinaryReader& reader)
    {
        MeshInstance instance;
        instance.name = reader.readText();
        instance.meshIndex = reader.read<uint32_t>();
        instance.position = reader.read<math::Vec3>();
        instance.rotation = reader.read<math::Quat>();
        instance.scale = reader.read<math::Vec3>();
        return instance;
    }

    void ModelCache::writeMaterial(BinaryWriter& writer, const MaterialData& material)
    {
        writer.writeText(material.name);
        writer.write(static_cast<uint8_t>(material.doubleSided));
        writer.write(static_cast<uint8_t>(material.transparent));
        writer.write(static_cast<uint8_t>(material.alphaMode));
        writer.write(material.alphaCutoff);
        writer.write(material.baseColorTexture);
        writer.write(material.normalTexture);
        writer.write(material.metallicTexture);
        writer.write(material.roughnessTexture);
        writer.write(material.occlusionTexture);
        writer.write(material.specularTexture);
        writer.write(material.emissiveTexture);
        writer.write(material.opacityTexture);
        writer.write(material.baseColor);
        writer.write(material.emissive);
        writer.write(material.metallic);
        writer.write(material.roughness);
    }

    MaterialData ModelCache::readMaterial(BinaryReader& reader)
    {
        MaterialData material;
        material.name = reader.readText();
        material.doubleSided = reader.read<uint8_t>() != 0;
        material.transparent = reader.read<uint8_t>() != 0;
        material.alphaMode = static_cast<AlphaMode>(reader.read<uint8_t>());
        material.alphaCutoff = reader.read<float>();
        material.baseColorTexture = reader.read<uint32_t>();
        material.normalTexture = reader.read<uint32_t>();
        material.metallicTexture = reader.read<uint32_t>();
        material.roughnessTexture = reader.read<uint32_t>();
        material.occlusionTexture = reader.read<uint32_t>();
        material.specularTexture = reader.read<uint32_t>();
        material.emissiveTexture = reader.read<uint32_t>();
        material.opacityTexture = reader.read<uint32_t>();
        material.baseColor = reader.read<math::Vec4>();
        material.emissive = reader.read<math::Vec3>();
        material.metallic = reader.read<float>();
        material.roughness = reader.read<float>();
        return material;
    }

    void ModelCache::readTextures(BinaryReader& reader, const std::filesystem::path& source, ModelData& model)
    {
        const size_t count = reader.readCount(1);

        for(size_t i = 0; i < count && reader.isGood(); ++i)
        {
            TextureRef& texture = model.texturesData.emplace_back();
            texture.path = (source.parent_path() / core::fromUtf8(reader.readText())).lexically_normal();
            texture.srgb = reader.read<uint8_t>() != 0;
        }
    }

    void ModelCache::readMaterials(BinaryReader& reader, ModelData& model)
    {
        const size_t count = reader.readCount(1);

        for(size_t i = 0; i < count && reader.isGood(); ++i)
            model.materialsData.push_back(readMaterial(reader));
    }

    bool ModelCache::isComplete(const PackedMesh& mesh)
    {
        const auto fits = [&mesh](uint32_t offset, uint32_t count, const GroupRange& groups)
        {
            if(uint64_t{offset} + count > mesh.indexWords.size() * mesh.getIndicesPerWord() || uint64_t{groups.first} + groups.count > mesh.groups.size())
                return false;

            const auto first = mesh.groups.begin() + groups.first;
            return std::all_of(first, first + groups.count, [count](const TriangleGroup& group) { return uint64_t{group.indexOffset} + group.indexCount <= count; });
        };

        return std::ranges::all_of(mesh.parts, [&fits](const MeshPart& part)
        {
            return fits(part.indexOffset, part.indexCount, part.groups)
                && std::ranges::all_of(part.levels, [&fits](const MeshLevel& level) { return fits(level.indexOffset, level.indexCount, level.groups); });
        });
    }

    bool ModelCache::isComplete(const ModelData& model)
    {
        for(const MeshInstance& instance : model.instances)
        {
            if(instance.meshIndex >= model.packedMeshes.size())
                return false;
        }

        return std::ranges::all_of(model.packedMeshes, [&model](const PackedMesh& mesh)
        {
            const bool hasMaterials = std::ranges::all_of(mesh.parts, [&model](const MeshPart& part)
            {
                return part.materialIndex == MeshPart::k_noMaterial || part.materialIndex < model.materialsData.size();
            });

            return hasMaterials && isComplete(mesh);
        });
    }

    bool ModelCache::hasAllTextures(const ModelData& model)
    {
        return std::all_of(model.texturesData.begin(), model.texturesData.end(), [](const TextureRef& texture)
        {
            std::error_code error;
            return std::filesystem::is_regular_file(texture.path, error);
        });
    }

    std::filesystem::path ModelCache::getFile(AssetId id) const
    {
        std::filesystem::path file = m_directory / id.toString();
        file += k_extension;
        return file;
    }
} //namespace vlx::engine::assets
