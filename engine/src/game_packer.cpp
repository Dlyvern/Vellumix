#include "engine/game_packer.hpp"

#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/assets/texture_import.hpp"
#include "engine/far_versions.hpp"
#include "engine/saved_light.hpp"

#include "assets/binary_file.hpp"
#include "assets/dds_loader.hpp"
#include "assets/imported_texture.hpp"
#include "assets/model_cache.hpp"
#include "assets/parallel_files.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_file.hpp"
#include "assets/texture_source.hpp"
#include "far/far_cache.hpp"
#include "material_textures.hpp"
#include "model_reader.hpp"
#include "model_settings.hpp"
#include "pack/pack_far_cell.hpp"
#include "pack/pack_file.hpp"
#include "pack/pack_model.hpp"
#include "pack/pack_names.hpp"
#include "pack/pack_program.hpp"
#include "pack/pack_scene.hpp"
#include "pack/pack_texture.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <chrono>
#include <deque>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::engine
{
    static constexpr float k_modelShare = 0.1f;
    static constexpr float k_planShare = 0.2f;
    static constexpr double k_programCost = 32.0 * 1024.0 * 1024.0;

    static std::vector<std::byte> readFile(const std::filesystem::path& file)
    {
        const std::optional<assets::FileStamp> stamp = assets::readFileStamp(file);
        return stamp ? assets::BinaryReader(file).readValues<std::byte>(stamp->size) : std::vector<std::byte>();
    }

    struct GamePacker::Model
    {
        assets::AssetId id;
        std::filesystem::path path;
        assets::ImportSettings settings;
        std::optional<ModelReader::Result> read;
        std::vector<MaterialTextures::UsedMaterial> materials;
        std::vector<PackModel::Texture> textures;
        uint64_t bytes{0};

        std::string getName() const
        {
            return core::toUtf8(path.stem());
        }
    };

    struct GamePacker::Texture
    {
        assets::TextureSource source;
        assets::TextureImport settings;
        uint64_t bytes{0};
        bool isConverted{false};

        std::string makeKey() const
        {
            std::string key;

            for(const std::filesystem::path& file : source.channels ? std::vector(source.channels->begin(), source.channels->end()) : std::vector{source.path})
                key += core::toUtf8(file) + '|';

            if(source.channels || assets::isImage(source.path))
                key += std::format("{}|{}|{}|{}|", static_cast<int>(settings.kind), settings.alphaCutoff, settings.compressed, settings.flipGreen);

            return key + std::to_string(settings.maximumSize);
        }

        double getCost() const
        {
            constexpr double k_convertCost = 20.0;
            return static_cast<double>(bytes) * (isConverted ? 1.0 : k_convertCost);
        }
    };

    struct GamePacker::Program
    {
        std::string setup;
        std::vector<assets::AssetId> materials;
    };

    struct GamePacker::Plan
    {
        std::vector<Model> models;
        std::vector<Program> programs;
        std::vector<Texture> textures;
        std::map<std::string, uint32_t> textureNumbers;
        std::vector<PackFarCell> farCells;
        uint64_t farBytes{0};
        size_t missingFarCount{0};
        SavedLight light;
        double cost{0.0};
    };

    GamePacker::GamePacker(core::ThreadPool& threadPool, const assets::AssetDatabase& database, Job job) : m_threadPool(threadPool), m_database(database), m_job(std::move(job))
    {
        m_work = std::async(std::launch::async, [this] { return pack(); });
    }

    GamePacker::~GamePacker()
    {
        cancel();
    }

    void GamePacker::cancel()
    {
        m_cancelled = true;
    }

    bool GamePacker::isBusy() const
    {
        return m_work.valid() && m_work.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
    }

    GamePacker::Result GamePacker::take()
    {
        return m_work.get();
    }

    std::string GamePacker::getStep() const
    {
        const std::lock_guard lock(m_mutex);
        return m_step;
    }

    float GamePacker::getFraction() const
    {
        return m_fraction;
    }

    void GamePacker::setStep(std::string step)
    {
        const std::lock_guard lock(m_mutex);
        m_step = std::move(step);
    }

    void GamePacker::addProgress(double cost, const Plan& plan)
    {
        m_doneCost += cost;
        m_fraction = k_planShare + (1.0f - k_planShare) * static_cast<float>(m_doneCost / std::max(plan.cost, 1.0));
    }

    GamePacker::Result GamePacker::pack()
    {
        constexpr uint64_t k_alwaysFree = 512ull * 1024 * 1024;

        const auto start = std::chrono::steady_clock::now();
        const std::filesystem::path folder = m_job.file.parent_path();
        Result result;
        PackContents& contents = result.contents;

        const auto stop = [&](Problem problem)
        {
            result.problem = m_cancelled ? Problem::Cancelled : problem;
            return result;
        };

        setStep("Reading the scene");

        const std::optional<std::filesystem::path> path = m_database.findPath(m_job.startScene);
        const std::optional<PackScene> scene = path ? PackScene::read(*path, m_database) : std::nullopt;

        if(!scene)
            return stop(Problem::SceneUnreadable);

        Plan plan;

        if(m_job.includesLight)
            plan.light = SavedLight::find(m_database, m_job.startScene);

        const std::vector<assets::AssetId> models = findModels(*scene);
        planModels(models, plan);
        makeFarVersions(*path, *scene);
        planFarVersions(*scene, plan);
        planTextures(plan);

        if(m_cancelled)
            return stop(Problem::Cancelled);

        contents.hasCamera = scene->hasCamera;
        contents.missingCount = scene->missingCount + models.size() - plan.models.size() + plan.missingFarCount;
        contents.missingCount += std::ranges::count_if(m_job.materials.getFiles(), [](const auto& material) { return !material.second.isValid(); });
        result.neededBytes = plan.light.bytes + plan.farBytes;

        for(const Model& model : plan.models)
            result.neededBytes += model.bytes;

        for(const Texture& texture : plan.textures)
            result.neededBytes += texture.bytes * (texture.isConverted ? 1 : 2);

        std::error_code error;
        std::filesystem::create_directories(folder, error);
        const std::filesystem::space_info space = std::filesystem::space(folder, error);
        result.freeBytes = error ? std::numeric_limits<uint64_t>::max() : space.available;

        if(result.freeBytes < result.neededBytes + k_alwaysFree)
            return stop(Problem::DiskFull);

        assets::removeOutdatedFiles(folder, [](const std::filesystem::path&) { return false; });

        PackWriter writer(m_job.file);
        writer.add(std::string(pack::k_startScene), std::as_bytes(std::span(&m_job.startScene.value, 1)));
        writer.add(pack::getSceneName(m_job.startScene), std::as_bytes(std::span(scene->text)));

        for(const auto& [place, cell] : scene->cells)
            writer.add(pack::getCellName(m_job.startScene, place), std::as_bytes(std::span(cell.text)));

        if(const std::vector<std::byte> settings = readFile(m_job.settings); !settings.empty())
            writer.add(std::string(pack::k_settings), settings);

        std::string libraries;

        for(const std::string& library : m_job.libraries)
            libraries += library + '\n';

        if(!libraries.empty())
            writer.add(std::string(pack::k_libraries), std::as_bytes(std::span(libraries)));

        std::string materials;

        for(const auto& [name, id] : m_job.materials.getFiles())
        {
            if(id.isValid())
                materials += id.toString() + ' ' + name + '\n';
        }

        if(!materials.empty())
            writer.add(std::string(pack::k_scriptMaterials), std::as_bytes(std::span(materials)));

        const bool isWritten = writePrograms(plan, writer, contents) && writeModels(plan, writer, contents) && writeTextures(plan, writer, contents)
            && writeFarVersions(plan, writer, contents) && writeLight(plan, writer, contents);

        if(!isWritten)
            return stop(Problem::NotWritten);

        setStep("Finishing the file");

        if(!writer.finish())
        {
            VLX_ERROR("Failed to write {}", core::toUtf8(m_job.file));
            return stop(Problem::NotWritten);
        }

        contents.totalBytes = writer.getSize();
        m_fraction = 1.0f;

        VLX_INFO("Packed {}: {} models, {} materials, {} textures, {} custom shaders, {} far versions, {} places with saved light, {:.1f} MB in {:.1f} s", core::toUtf8(m_job.file.filename()), contents.modelCount, contents.materialCount, contents.textureCount, contents.shaderCount,
            contents.farCellCount, contents.lightPlaceCount, static_cast<double>(contents.totalBytes) / (1024.0 * 1024.0), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());

        return result;
    }

    std::vector<assets::AssetId> GamePacker::findModels(const PackScene& scene) const
    {
        std::vector<assets::AssetId> models = scene.models;

        for(const assets::AssetId material : m_job.materials.getIds())
        {
            if(std::ranges::find(models, material) == models.end())
                models.push_back(material);
        }

        return models;
    }

    void GamePacker::planModels(std::span<const assets::AssetId> models, Plan& plan)
    {
        for(size_t i = 0; i < models.size() && !m_cancelled; ++i)
        {
            Model model;
            model.id = models[i];
            model.path = m_database.findPath(model.id).value_or(std::filesystem::path());
            model.settings = readModelSettings(m_database, model.path);
            m_fraction = k_modelShare * static_cast<float>(i) / static_cast<float>(models.size());

            if(!readModel(model, k_modelShare / static_cast<float>(models.size())))
                continue;

            const assets::ModelData& data = model.read->model;
            const MaterialTextures textures(m_database, data, model.settings, model.read->materials);
            const std::vector<std::optional<assets::TextureImport>> imports = textures.findImports();

            model.materials = textures.getMaterials();
            addPrograms(plan, model);
            model.textures.resize(imports.size());

            for(size_t texture = 0; texture < imports.size(); ++texture)
            {
                if(!imports[texture])
                    continue;

                const uint32_t number = addTexture(plan, {textures.getSource(texture), *imports[texture]});
                model.textures[texture] = {number, textures.getTextures()[texture].srgb, imports[texture]->kind, textures.findTiling(texture), textures.isAlwaysFullSize(texture), textures.isCombined(texture)};
            }

            for(const assets::PackedMesh& mesh : data.packedMeshes)
                model.bytes += std::span(mesh.vertices).size_bytes() + std::span(mesh.indexWords).size_bytes() + std::span(mesh.groups).size_bytes();

            if(model.read->cached)
                model.read.reset();

            plan.cost += static_cast<double>(model.bytes);
            plan.models.push_back(std::move(model));
        }
    }

    bool GamePacker::readModel(Model& model, float share)
    {
        constexpr std::chrono::milliseconds k_pause{30};

        const float firstFraction = m_fraction;
        const std::filesystem::path cacheDirectory = m_database.getCacheDirectory();
        ModelReader reader(m_threadPool, {model.path, model.id, cacheDirectory, findModelMaterials(m_database, model.path, model.settings)});

        while(!reader.waitFor(k_pause))
        {
            if(m_cancelled)
                reader.cancel();

            switch(reader.getStep())
            {
                case ModelReader::Step::Importing: setStep("Importing " + model.getName()); break;
                case ModelReader::Step::MakingLevels: setStep("Making detail levels of " + model.getName()); break;
                default: setStep("Reading " + model.getName()); break;
            }

            m_fraction = firstFraction + reader.getFraction() * share;
        }

        model.read = reader.take();

        if(!model.read)
        {
            if(!m_cancelled)
                VLX_ERROR("The game gets no {}, it could not be read", core::toUtf8(model.path.filename()));

            return false;
        }

        if(!model.read->cached && model.read->cacheKey)
            model.read->cached = assets::ModelCache(cacheDirectory).save(*model.read->cacheKey, model.path, model.read->model);

        return true;
    }

    uint32_t GamePacker::addTexture(Plan& plan, Texture texture)
    {
        const auto [number, isNew] = plan.textureNumbers.try_emplace(texture.makeKey(), static_cast<uint32_t>(plan.textures.size()));

        if(isNew)
            plan.textures.push_back(std::move(texture));

        return number->second;
    }

    void GamePacker::addPrograms(Plan& plan, const Model& model)
    {
        for(const MaterialTextures::UsedMaterial& material : model.materials)
        {
            if(material.shader.empty())
                continue;

            auto program = std::ranges::find(plan.programs, material.shader, &Program::setup);

            if(program == plan.programs.end())
            {
                program = plan.programs.insert(program, Program{material.shader, {}});
                plan.cost += k_programCost;
            }

            if(std::ranges::find(program->materials, material.source) == program->materials.end())
                program->materials.push_back(material.source);
        }
    }

    void GamePacker::makeFarVersions(const std::filesystem::path& path, const PackScene& scene)
    {
        constexpr std::chrono::milliseconds k_pause{30};

        if(scene.cells.empty() || scene.loadsEverything || m_cancelled)
            return;

        setStep("Checking the far versions");
        FarVersions::Job job{path, m_job.startScene, m_database.getCacheDirectory(), {}};

        for(const auto& [place, cell] : scene.cells)
            job.addModels(cell.info, m_database);

        FarVersions versions(m_threadPool);
        versions.start(std::move(job));

        while(versions.isBusy())
        {
            if(m_cancelled)
                versions.cancel();

            if(const auto [madeCount, count] = versions.getProgress(); count > 0)
            {
                setStep(std::format("Making far version {} of {}", std::min(madeCount + 1, count), count));
                m_fraction = k_modelShare + (k_planShare - k_modelShare) * static_cast<float>(madeCount) / static_cast<float>(count);
            }

            std::this_thread::sleep_for(k_pause);
        }

        versions.finish();
    }

    void GamePacker::planFarVersions(const PackScene& scene, Plan& plan) const
    {
        if(scene.loadsEverything || m_cancelled)
            return;

        const FarCache cache(m_database.getCacheDirectory(), m_job.startScene);

        for(const auto& [place, cell] : scene.cells)
        {
            const std::optional<assets::FileStamp> stamp = assets::readFileStamp(cache.getFile(place));

            if(!stamp)
            {
                VLX_WARN("The far version of the area {} could not be made, the game shows nothing there from far away", place.getName());
                ++plan.missingFarCount;
                continue;
            }

            plan.farCells.push_back({place, cell.info.bounds});
            plan.farBytes += stamp->size;
        }

        plan.cost += static_cast<double>(plan.farBytes);
    }

    void GamePacker::planTextures(Plan& plan)
    {
        setStep("Measuring textures");

        assets::forEachFileInParallel(plan.textures.size(), [&](size_t i)
        {
            if(!m_cancelled)
                measure(plan.textures[i]);
        });

        for(const Texture& texture : plan.textures)
            plan.cost += texture.getCost();

        plan.cost += static_cast<double>(plan.light.bytes);
    }

    void GamePacker::measure(Texture& texture) const
    {
        const assets::TextureCache cache(m_database.getCacheDirectory(), m_database.getRoot());
        const std::optional<assets::TextureCacheKey> key = cache.makeKey(texture.source, texture.settings);
        std::optional<assets::TextureFile> file = key ? cache.find(*key) : std::nullopt;

        if(!file && !texture.source.channels)
            file = assets::findDds(texture.source.path);

        texture.isConverted = file.has_value();

        if(!file)
        {
            uint32_t width = 0;
            uint32_t height = 0;

            for(const std::filesystem::path& part : texture.source.getFiles())
            {
                assets::TextureData layout;

                if(assets::loadTextureLayout(part, layout))
                {
                    width = std::max(width, layout.width);
                    height = std::max(height, layout.height);
                }
            }

            file.emplace().layout.mipmaps = assets::TextureImporter::getMipmaps(texture.settings, width, height);
        }

        texture.bytes = file->getBytes(file->findLevel(texture.settings.maximumSize));
    }

    bool GamePacker::writePrograms(const Plan& plan, PackWriter& writer, PackContents& contents)
    {
        const auto findPath = [this](assets::AssetId material) { return m_database.findPath(material).value_or(std::filesystem::path()); };

        std::vector<std::future<std::vector<std::byte>>> making;
        making.reserve(plan.programs.size());

        for(const Program& program : plan.programs)
        {
            making.push_back(m_threadPool.submit([this, setup = program.setup, material = m_database.getMaterialPath(findPath(program.materials.front()))]
            {
                const std::optional<SceneProgram> made = m_job.makeProgram && !m_cancelled ? m_job.makeProgram(material, setup) : std::nullopt;
                return made ? writePackProgram(*made) : std::vector<std::byte>();
            }));
        }

        for(size_t i = 0; i < making.size(); ++i)
        {
            setStep(std::format("Making custom shader {} of {}", i + 1, making.size()));

            const std::vector<std::byte> bytes = making[i].get();
            addProgress(k_programCost, plan);

            if(m_cancelled)
                continue;

            if(!bytes.empty())
            {
                writer.add(pack::getShaderName(static_cast<uint32_t>(i)), bytes);
                contents.shaderBytes += bytes.size();
                ++contents.shaderCount;
                continue;
            }

            for(const assets::AssetId material : plan.programs[i].materials)
                VLX_WARN("The game shows the material {} with its normal look, its shader could not be made", core::toUtf8(findPath(material).stem()));

            contents.brokenMaterialCount += plan.programs[i].materials.size();
        }

        if(contents.shaderCount > 0)
        {
            const uint64_t version = ScenePrograms::readShaderVersion();
            writer.add(std::string(pack::k_shaderVersion), std::as_bytes(std::span(&version, 1)));
        }

        return !m_cancelled && writer.isGood();
    }

    bool GamePacker::writeModels(Plan& plan, PackWriter& writer, PackContents& contents)
    {
        for(Model& model : plan.models)
        {
            if(m_cancelled || !writer.isGood())
                return false;

            if(!model.read && !readModel(model, 0.0f))
                return false;

            setStep("Writing " + model.getName());

            assets::ModelData data = std::move(std::exchange(model.read, std::nullopt)->model);
            PackModel packed;
            packed.meshes.reserve(data.packedMeshes.size());

            for(assets::PackedMesh& mesh : data.packedMeshes)
            {
                const assets::MeshSettings settings = model.settings.getMesh(mesh.name);
                packed.meshes.push_back({std::move(mesh), settings});
            }

            packed.instances = std::move(data.instances);
            packed.materials = std::move(model.materials);
            packed.textures = std::move(model.textures);

            const std::vector<std::byte> bytes = packed.write();
            writer.add(pack::getModelName(model.id), bytes);

            if(!plan.farCells.empty() && !packed.meshes.empty())
                writer.add(pack::getMaterialsName(model.id), PackModel{.materials = packed.materials, .textures = packed.textures}.write());

            contents.modelCount += model.path.extension() != assets::k_materialExtension;
            contents.materialCount += packed.materials.size();
            contents.modelBytes += bytes.size();
            addProgress(static_cast<double>(model.bytes), plan);
        }

        return true;
    }

    bool GamePacker::writeTextures(const Plan& plan, PackWriter& writer, PackContents& contents)
    {
        const auto load = [cache = assets::TextureCache(m_database.getCacheDirectory(), m_database.getRoot())](const Texture& texture)
        {
            constexpr bool k_saves = true;

            const std::optional<assets::ImportedTexture> imported = assets::ImportedTexture::load(cache, texture.source, texture.settings, k_saves);
            return imported ? writePackTexture(imported->data) : std::vector<std::byte>();
        };

        std::deque<std::future<std::vector<std::byte>>> loading;
        size_t next = 0;

        for(size_t i = 0; i < plan.textures.size(); ++i)
        {
            const Texture& texture = plan.textures[i];
            setStep(std::format("{} texture {} of {}", texture.isConverted ? "Writing" : "Converting", i + 1, plan.textures.size()));

            for(; next < plan.textures.size() && loading.size() < m_threadPool.getThreadCount(); ++next)
                loading.push_back(m_threadPool.submit([load, texture = plan.textures[next]] { return load(texture); }));

            const std::vector<std::byte> bytes = loading.front().get();
            loading.pop_front();

            if(m_cancelled || !writer.isGood())
                return false;

            addProgress(texture.getCost(), plan);

            if(bytes.empty())
            {
                VLX_WARN("The game gets no {}, it could not be read", core::toUtf8(texture.source.getFiles().front().filename()));
                ++contents.missingCount;
                continue;
            }

            writer.add(pack::getTextureName(static_cast<uint32_t>(i)), bytes);
            contents.textureBytes += bytes.size();
            ++contents.textureCount;
        }

        return true;
    }

    bool GamePacker::writeFarVersions(const Plan& plan, PackWriter& writer, PackContents& contents)
    {
        const FarCache cache(m_database.getCacheDirectory(), m_job.startScene);
        std::vector<PackFarCell> written;
        setStep("Writing the far versions");

        for(const PackFarCell& cell : plan.farCells)
        {
            if(m_cancelled || !writer.isGood())
                return false;

            const std::optional<FarVersion> version = cache.load(cell.place);

            if(!version)
            {
                ++contents.missingCount;
                continue;
            }

            const std::vector<std::byte> bytes = readFile(cache.getFile(cell.place));
            addProgress(static_cast<double>(bytes.size()), plan);

            if(version->isEmpty())
                continue;

            writer.add(pack::getFarName(m_job.startScene, cell.place), bytes);
            contents.farBytes += bytes.size();
            written.push_back(cell);
        }

        if(!written.empty())
            writer.add(pack::getFarListName(m_job.startScene), PackFarCell::write(written));

        contents.farCellCount = written.size();
        return true;
    }

    bool GamePacker::writeLight(const Plan& plan, PackWriter& writer, PackContents& contents)
    {
        const SavedLight& light = plan.light;
        setStep("Writing the saved light");

        for(const std::filesystem::path& file : light.files)
        {
            if(m_cancelled || !writer.isGood())
                return false;

            const std::vector<std::byte> bytes = readFile(file);

            if(bytes.empty())
                continue;

            writer.add(pack::getLightName(m_job.startScene, core::toUtf8(file.lexically_relative(light.folder).generic_u8string())), bytes);
            contents.lightBytes += bytes.size();
            addProgress(static_cast<double>(bytes.size()), plan);
        }

        contents.lightPlaceCount = light.placeCount;
        return true;
    }
} //namespace vlx::engine
