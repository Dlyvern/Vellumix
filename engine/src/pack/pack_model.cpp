#include "pack/pack_model.hpp"

#include "assets/model_cache.hpp"

#include <utility>

namespace vlx::engine
{
    using assets::BinaryReader;
    using assets::BinaryWriter;
    using assets::ModelCache;

    static constexpr uint32_t k_formatVersion = 7;

    template<typename T>
    static void writeOptional(BinaryWriter& writer, const std::optional<T>& value)
    {
        writer.write(static_cast<uint8_t>(value.has_value()));
        writer.write(value.value_or(T{}));
    }

    template<typename T>
    static std::optional<T> readOptional(BinaryReader& reader)
    {
        const bool hasValue = reader.read<uint8_t>() != 0;
        const T value = reader.read<T>();
        return hasValue ? std::optional(value) : std::nullopt;
    }

    void PackModel::writeMaterial(BinaryWriter& writer, const MaterialTextures::UsedMaterial& material)
    {
        const auto& [data, settings, source, orm, occlusion, repeat, opacity, tint, refraction, thickness, decalChanges, hasFile, shader, boxValues] = material;
        const auto& [file, alphaMode, doubleSided, compressTextures, subsurface, subsurfaceColor, flutter] = settings;
        const auto& [changesColor, changesNormal, changesRoughness, changesGlow] = decalChanges;

        ModelCache::writeMaterial(writer, data);
        writeOptional(writer, alphaMode);
        writeOptional(writer, doubleSided);
        writer.write(subsurface);
        writer.write(subsurfaceColor);
        writer.write(flutter);
        writer.write(source.value);
        writer.write(orm);
        writer.write(occlusion);
        writer.write(repeat);
        writer.write(opacity);
        writer.write(tint);
        writer.write(refraction);
        writer.write(thickness);
        writer.write(changesColor);
        writer.write(changesNormal);
        writer.write(changesRoughness);
        writer.write(changesGlow);
        writer.write(hasFile);
        writer.writeText(shader);
        writer.writeCount(boxValues.size());

        for(const auto& [value, texture, content, smallestRepeat, cutsHoles] : boxValues)
        {
            writer.write(value);
            writeOptional(writer, texture);
            writer.write(content);
            writer.write(smallestRepeat);
            writer.write(cutsHoles);
        }
    }

    MaterialTextures::UsedMaterial PackModel::readMaterial(BinaryReader& reader)
    {
        MaterialTextures::UsedMaterial material;
        material.data = ModelCache::readMaterial(reader);
        material.settings.alphaMode = readOptional<assets::AlphaMode>(reader);
        material.settings.doubleSided = readOptional<bool>(reader);
        material.settings.subsurface = reader.read<float>();
        material.settings.subsurfaceColor = reader.read<math::Vec3>();
        material.settings.flutter = reader.read<float>();
        material.source.value = reader.read<uint64_t>();
        material.orm = reader.read<uint32_t>();
        material.occlusion = reader.read<float>();
        material.repeat = reader.read<math::Vec2>();
        material.opacity = reader.read<float>();
        material.tint = reader.read<math::Vec3>();
        material.refraction = reader.read<float>();
        material.thickness = reader.read<float>();
        material.decalChanges.color = reader.read<bool>();
        material.decalChanges.normal = reader.read<bool>();
        material.decalChanges.roughness = reader.read<bool>();
        material.decalChanges.glow = reader.read<bool>();
        material.hasFile = reader.read<bool>();
        material.shader = reader.readText();

        const size_t boxCount = reader.readCount(1);

        for(size_t i = 0; i < boxCount && reader.isGood(); ++i)
        {
            MaterialTextures::BoxValue& box = material.boxValues.emplace_back();
            box.value = reader.read<math::Vec3>();
            box.texture = readOptional<uint32_t>(reader);
            box.content = reader.read<assets::TextureContent>();
            box.smallestRepeat = reader.read<float>();
            box.cutsHoles = reader.read<bool>();
        }

        return material;
    }

    std::vector<std::byte> PackModel::write() const
    {
        std::vector<std::byte> bytes;
        BinaryWriter writer(bytes);

        writer.write(k_formatVersion);
        writer.write(static_cast<uint32_t>(sizeof(assets::PackedVertex)));
        writer.writeCount(meshes.size());

        for(const auto& [mesh, settings] : meshes)
        {
            const auto& [detail, sway] = settings;

            ModelCache::writeMesh(writer, mesh);
            writer.write(detail);
            writer.write(sway);
        }

        writer.writeCount(instances.size());

        for(const assets::MeshInstance& instance : instances)
            ModelCache::writeInstance(writer, instance);

        writer.writeCount(materials.size());

        for(const MaterialTextures::UsedMaterial& material : materials)
            writeMaterial(writer, material);

        writer.writeCount(textures.size());

        for(const auto& [number, srgb, kind, tiling, alwaysFullSize, combined] : textures)
        {
            writer.write(number);
            writer.write(srgb);
            writer.write(kind);
            writer.write(tiling);
            writer.write(alwaysFullSize);
            writer.write(combined);
        }

        writer.finish();
        return bytes;
    }

    std::optional<PackModel> PackModel::read(std::span<const std::byte> bytes)
    {
        BinaryReader reader(bytes);

        if(reader.read<uint32_t>() != k_formatVersion || reader.read<uint32_t>() != sizeof(assets::PackedVertex))
            return std::nullopt;

        PackModel model;
        const size_t meshCount = reader.readCount(1);

        for(size_t i = 0; i < meshCount && reader.isGood(); ++i)
        {
            Mesh& mesh = model.meshes.emplace_back();
            mesh.mesh = ModelCache::readMesh(reader);
            mesh.settings.detail = reader.read<DetailLevel>();
            mesh.settings.sway = reader.read<float>();
        }

        const size_t instanceCount = reader.readCount(1);

        for(size_t i = 0; i < instanceCount && reader.isGood(); ++i)
            model.instances.push_back(ModelCache::readInstance(reader));

        const size_t materialCount = reader.readCount(1);

        for(size_t i = 0; i < materialCount && reader.isGood(); ++i)
            model.materials.push_back(readMaterial(reader));

        const size_t textureCount = reader.readCount(1);

        for(size_t i = 0; i < textureCount && reader.isGood(); ++i)
        {
            Texture& texture = model.textures.emplace_back();
            texture.number = reader.read<uint32_t>();
            texture.srgb = reader.read<bool>();
            texture.kind = reader.read<assets::TextureKind>();
            texture.tiling = reader.read<gpu::TextureTiling>();
            texture.alwaysFullSize = reader.read<bool>();
            texture.combined = reader.read<bool>();
        }

        return reader.finish() ? std::optional(std::move(model)) : std::nullopt;
    }
} //namespace vlx::engine
