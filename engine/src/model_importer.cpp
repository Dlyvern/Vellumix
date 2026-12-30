#include "engine/model_importer.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/texture_data.hpp"

#include "assets/material_unpacker.hpp"
#include "assets/model_cache.hpp"
#include "assets/texture_finder.hpp"
#include "model_reader.hpp"

#include "vellumix/core/log.hpp"

#include <chrono>
#include <format>
#include <span>
#include <system_error>
#include <utility>

namespace vlx::engine
{
    ModelImporter::ModelImporter(core::ThreadPool& threadPool, const assets::AssetDatabase& database, std::filesystem::path source)
        : m_source(std::move(source)), m_root(database.getRoot()), m_cacheDirectory(database.getCacheDirectory()), m_id(database.findId(m_source)),
          m_reader(std::make_unique<ModelReader>(threadPool, ModelReader::Source{m_source, {}, m_cacheDirectory}))
    {
        m_work = std::async(std::launch::async, [this] { return read(); });
    }

    ModelImporter::~ModelImporter()
    {
        cancel();

        if(m_work.valid())
            m_work.wait();
    }

    void ModelImporter::update()
    {
        if(!m_work.valid() || isBusy())
            return;

        const bool succeeded = m_work.get();

        if(m_state == State::Reading)
        {
            m_state = succeeded ? State::Ready : State::ReadFailed;
        }
        else if(succeeded)
        {
            m_copies.keep();
            m_import.settings = std::move(m_settings);
            m_state = State::Finished;
        }
        else
        {
            m_copies.remove();
            m_state = State::CopyFailed;
        }
    }

    void ModelImporter::copyInto(const std::filesystem::path& folder, const assets::ImportSettings& settings, std::optional<std::string> materialFolder)
    {
        if(m_state != State::Ready && m_state != State::CopyFailed)
            return;

        m_state = State::Copying;
        m_settings = settings;
        m_materialFolder = std::move(materialFolder);
        m_copiedShare = 0.0f;
        m_work = std::async(std::launch::async, [this, folder] { return copyFiles(folder); });
    }

    void ModelImporter::cancel()
    {
        m_cancelled = true;
        m_reader->cancel();
    }

    bool ModelImporter::isBusy() const
    {
        return m_work.valid() && m_work.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
    }

    ModelImporter::State ModelImporter::getState() const
    {
        return m_state;
    }

    std::string ModelImporter::getStep() const
    {
        if(m_state == State::Copying)
            return "Copying the files";

        return m_reader->getStep() == ModelReader::Step::MakingLevels ? "Making detail levels" : "Reading the model";
    }

    float ModelImporter::getFraction() const
    {
        return m_state == State::Copying ? m_copiedShare.load() : m_reader->getFraction();
    }

    bool ModelImporter::isInProject() const
    {
        return m_id.has_value();
    }

    const ModelImport& ModelImporter::getImport() const
    {
        return m_import;
    }

    const std::filesystem::path& ModelImporter::getModelPath() const
    {
        return m_modelPath;
    }

    bool ModelImporter::read()
    {
        std::optional<ModelReader::Result> result = m_reader->take();

        if(!result)
            return false;

        m_model = std::move(result->model);
        describeMeshes();
        describeMaterials();
        return true;
    }

    void ModelImporter::describeMeshes()
    {
        std::vector<math::AABB> meshBounds;

        for(const assets::PackedMesh& mesh : m_model.packedMeshes)
        {
            m_import.meshes.push_back(mesh.name);
            meshBounds.push_back(mesh.bounds);

            for(const assets::MeshPart& part : mesh.parts)
                m_import.triangleCount += part.indexCount / 3;
        }

        m_import.setBounds(m_model.instances, meshBounds);
    }

    void ModelImporter::describeMaterials()
    {
        const std::span<const assets::TextureRef> textures = m_model.texturesData;

        for(const assets::MaterialData& material : m_model.materialsData)
        {
            const bool isSeeThrough = material.baseColorTexture < textures.size() && hasAlpha(textures[material.baseColorTexture]);

            ModelImport::MaterialGuess& guess = m_import.materials.emplace_back();
            guess.name = material.name;
            guess.alphaMode = material.getSurface();

            if(isSeeThrough && guess.alphaMode == assets::AlphaMode::Opaque)
                guess.alphaMode = assets::AlphaMode::Mask;

            m_import.hasPackedSpecular |= material.hasPackedSpecular();
        }

        for(const assets::TextureRef& texture : textures)
        {
            if(texture.embedded.empty() && !isFile(texture.path))
                m_import.missingTextures.push_back(texture.originalPath);
        }
    }

    bool ModelImporter::isFile(const std::filesystem::path& path)
    {
        std::error_code error;
        return std::filesystem::is_regular_file(path, error);
    }

    bool ModelImporter::hasAlpha(const assets::TextureRef& texture)
    {
        assets::TextureData smallest;

        if(isFile(texture.path))
            assets::loadSmallTexture(texture.path, 1, smallest);

        return smallest.format == gpu::Format::BC3Unorm;
    }

    bool ModelImporter::copyFiles(const std::filesystem::path& folder)
    {
        const std::filesystem::path modelFolder = isInProject() ? m_source.parent_path() : findFreeFolder(folder / m_source.stem());
        const std::filesystem::path textureFolder = isInProject() ? assets::TextureFinder::getMediaFolder(m_source) : modelFolder / "textures";
        const assets::AssetId id = m_id ? *m_id : assets::AssetId::generate();

        m_modelPath = modelFolder / m_source.filename();

        std::optional<std::vector<std::filesystem::path>> texturePaths = copyTextures(textureFolder);

        if(!texturePaths || (!isInProject() && !copyModel(id)) || m_cancelled)
            return false;

        for(size_t i = 0; i < texturePaths->size(); ++i)
            m_model.texturesData[i].path = std::move((*texturePaths)[i]);

        if(!unpackMaterials())
            return false;

        saveInCache(id);
        return true;
    }

    std::optional<std::vector<std::filesystem::path>> ModelImporter::copyTextures(const std::filesystem::path& folder)
    {
        const std::vector<assets::TextureRef>& textures = m_model.texturesData;

        std::vector<std::string> originalPaths;
        std::vector<std::filesystem::path> paths;

        for(const assets::TextureRef& texture : textures)
        {
            originalPaths.push_back(texture.originalPath);
            paths.push_back(texture.path);
        }

        const std::vector<std::filesystem::path> names = assets::TextureFinder::chooseNames(originalPaths);

        for(size_t i = 0; i < textures.size() && !m_cancelled; ++i)
        {
            m_copiedShare = static_cast<float>(i) / static_cast<float>(textures.size());

            if(names[i].empty() || !needsCopy(textures[i]))
                continue;

            paths[i] = folder / names[i];

            if(isFile(paths[i]))
                continue;

            if(!m_copies.createFolder(paths[i].parent_path()))
                return std::nullopt;

            if(textures[i].embedded.empty() ? !m_copies.copyFile(textures[i].path, paths[i]) : !m_copies.writeFile(textures[i].embedded, paths[i]))
                return std::nullopt;
        }

        m_copiedShare = 1.0f;
        return paths;
    }

    bool ModelImporter::copyModel(assets::AssetId id)
    {
        if(!m_copies.createFolder(m_modelPath.parent_path()))
            return false;

        const std::filesystem::path metaPath = assets::getMetaPath(m_modelPath);
        m_copies.add(metaPath);

        assets::AssetMeta meta;
        meta.id = id;
        meta.needsImport = true;

        return assets::saveAssetMeta(metaPath, meta) && m_copies.copyFile(m_source, m_modelPath);
    }

    bool ModelImporter::unpackMaterials()
    {
        if(!m_materialFolder)
            return true;

        const std::optional<std::filesystem::path> folder = assets::findMaterialFolder(m_root, m_modelPath.parent_path(), *m_materialFolder);

        if(!folder)
        {
            VLX_ERROR("'{}' is no folder for materials", *m_materialFolder);
            return false;
        }

        assets::MaterialUnpacker unpacker(m_root, m_modelPath, *folder, m_settings, m_copies);

        for(size_t i = 0; i < m_model.materialsData.size() && !m_cancelled; ++i)
        {
            const assets::MaterialData& material = m_model.materialsData[i];
            std::optional<assets::AssetReference> file = unpacker.unpack(material, m_import.materials[i].alphaMode, m_model.texturesData);

            if(!file)
                return false;

            m_settings.materials[material.name].file = std::move(file);
        }

        return !m_cancelled;
    }

    void ModelImporter::saveInCache(assets::AssetId id) const
    {
        if(const std::optional<assets::ModelCacheKey> key = assets::ModelCache::makeKey(id, m_modelPath))
            assets::ModelCache(m_cacheDirectory).save(*key, m_modelPath, m_model);
    }

    bool ModelImporter::needsCopy(const assets::TextureRef& texture) const
    {
        const bool exists = isFile(texture.path);
        const std::filesystem::path relative = texture.path.lexically_normal().lexically_relative(m_root);

        if(isInProject() && exists && !relative.empty() && *relative.begin() != "..")
            return false;

        return exists || !texture.embedded.empty();
    }

    std::filesystem::path ModelImporter::findFreeFolder(const std::filesystem::path& wanted)
    {
        std::filesystem::path folder = wanted;
        std::error_code error;

        for(int number = 2; std::filesystem::exists(folder, error); ++number)
        {
            folder = wanted;
            folder += std::format(" {}", number);
        }

        return folder;
    }
} //namespace vlx::engine
