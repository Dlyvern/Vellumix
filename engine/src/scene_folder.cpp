#include "scene_folder.hpp"

#include "scene_cells.hpp"

#include "assets/asset_json.hpp"
#include "assets/parallel_files.hpp"

#include "engine/map_tile.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr std::string_view k_folderEnding = ".cells";
        constexpr std::string_view k_newEnding = ".new";
        constexpr std::string_view k_oldEnding = ".old";
    } //namespace

    SceneFolder::SceneFolder(std::filesystem::path scene) : m_scene(std::move(scene)), m_unfinished(addEnding(m_scene, k_newEnding))
    {

    }

    std::string SceneFolder::getFileName(const CellPlace& place)
    {
        return place.getName() + std::string(k_cellExtension);
    }

    nlohmann::json SceneFolder::parseCell(std::string_view text, const std::string& name)
    {
        nlohmann::json cell;
        int formatVersion = 0;

        try
        {
            cell = nlohmann::json::parse(text);
            formatVersion = cell.at("formatVersion").get<int>();
        }
        catch(const std::exception& error)
        {
            throw std::runtime_error(std::format("{}: {}", name, error.what()));
        }

        if(formatVersion != SceneCells::k_formatVersion)
            throw std::runtime_error(std::format("{} has format {}, that is not supported", name, formatVersion));

        return cell;
    }

    nlohmann::json SceneFolder::read() const
    {
        Main main = readMain();
        std::vector<CellPlace> places;

        for(const auto& [place, info] : main.cells)
            places.push_back(place);

        std::vector<nlohmann::json> cells = readCells(main, places);

        if(!main.unknown.is_null())
            cells.push_back(std::move(main.unknown));

        addObjects(std::move(cells), main.json);
        return std::move(main.json);
    }

    SceneFolder::Main SceneFolder::readMain() const
    {
        Main main;
        main.json = readJson(m_scene);
        const int formatVersion = main.json.at("formatVersion").get<int>();

        if(formatVersion != SceneCells::k_formatVersion && formatVersion != SceneCells::k_oneFileVersion)
            throw std::runtime_error(std::format("scene format {} is not supported", formatVersion));

        std::optional<Index> index = readIndex(main.json);
        main.json.erase("cells");

        if(!index)
            return main;

        std::set<CellPlace> found;
        std::vector<std::filesystem::path> unknown;

        for(const std::filesystem::path& file : findFiles(index->folder, k_cellExtension))
        {
            const std::optional<CellPlace> place = CellPlace::fromName(core::toUtf8(file.stem()));

            if(place && index->cells.contains(*place))
                found.insert(*place);
            else
                unknown.push_back(file);
        }

        for(const auto& [place, info] : index->cells)
        {
            if(!found.contains(place))
                throw std::runtime_error(std::format("{} is missing in {}", getFileName(place), core::toUtf8(index->folder)));
        }

        main.folder = std::move(index->folder);
        main.cells = std::move(index->cells);

        if(unknown.empty())
            return main;

        VLX_WARN("{} files in {} are not in the list of {}, their objects are loaded too", unknown.size(), core::toUtf8(main.folder), core::toUtf8(m_scene.filename()));
        main.unknown = {{"formatVersion", SceneCells::k_formatVersion}, {"entities", nlohmann::json::array()}};
        addObjects(readCellFiles(unknown), main.unknown);
        return main;
    }

    std::vector<nlohmann::json> SceneFolder::readCells(const Main& main, std::span<const CellPlace> places) const
    {
        std::vector<std::filesystem::path> files;

        for(const CellPlace& place : places)
            files.push_back(main.folder / getFileName(place));

        return readCellFiles(files);
    }

    size_t SceneFolder::write(const SceneText& text, const KeptCells& kept) const
    {
        finishSaving();

        nlohmann::json previous = nlohmann::json::object();
        std::optional<Index> previousIndex;

        try
        {
            if(std::filesystem::exists(m_scene))
                previous = readJson(m_scene);

            previousIndex = readIndex(previous);
        }
        catch(const std::exception& error)
        {
            VLX_WARN("The old version of the scene is damaged and gets replaced: {}", error.what());
        }

        const std::filesystem::path folder = chooseFolder(previousIndex);
        std::atomic<size_t> writtenCount{0};

        for(const std::filesystem::path& file : findFiles(folder, k_newEnding))
            std::filesystem::remove(file);

        std::map<CellPlace, CellInfo> infos = kept.cells;
        std::vector<std::pair<std::filesystem::path, std::string_view>> files;
        std::vector<std::string> copies;

        for(const auto& [place, info] : kept.cells)
        {
            const std::string name = getFileName(place);

            if(!std::filesystem::exists(kept.folder / name))
                throw std::runtime_error(std::format("{} is missing in {}", name, core::toUtf8(kept.folder)));

            if(kept.folder != folder)
                copies.push_back(name);
        }

        for(const auto& [place, cell] : text.cells)
        {
            if(!infos.emplace(place, addPrevious(place, cell, previousIndex ? &*previousIndex : nullptr)).second)
                throw std::logic_error(std::format("the cell {} is saved and kept at the same time", place.getName()));

            files.emplace_back(folder / getFileName(place), cell.text);
        }

        nlohmann::json list = nlohmann::json::array();

        for(const auto& [place, info] : infos)
            list.push_back(describe(place, info));

        try
        {
            if(!infos.empty())
                std::filesystem::create_directories(folder);

            forEachFile(files.size(), [&](size_t i)
            {
                const auto& [file, cell] = files[i];

                if(hasText(file, cell))
                    return;

                writeText(addEnding(file, k_newEnding), cell);
                ++writtenCount;
            });

            forEachFile(copies.size(), [&](size_t i)
            {
                std::filesystem::copy_file(kept.folder / copies[i], addEnding(folder / copies[i], k_newEnding), std::filesystem::copy_options::overwrite_existing);
                ++writtenCount;
            });

            nlohmann::json main = nlohmann::json::parse(text.main);
            main["cells"] = {{"folder", core::toUtf8(folder.filename())}, {"size", CellPlace::k_size}, {"list", std::move(list)}};

            if(previous.value("formatVersion", 0) == SceneCells::k_oneFileVersion)
                std::filesystem::copy_file(m_scene, addEnding(m_scene, k_oldEnding), std::filesystem::copy_options::skip_existing);

            writeText(m_unfinished, main.dump(4));
        }
        catch(const std::exception&)
        {
            std::error_code error;
            std::filesystem::remove(m_unfinished, error);

            for(const std::filesystem::path& file : findFiles(folder, k_newEnding))
                std::filesystem::remove(file, error);

            throw;
        }

        finishSaving();
        return writtenCount;
    }

    void SceneFolder::finishSaving() const
    {
        if(!std::filesystem::exists(m_unfinished))
            return;

        std::optional<Index> index;

        try
        {
            index = readIndex(readJson(m_unfinished));
        }
        catch(const std::exception&)
        {
            VLX_WARN("Saving {} was interrupted, the version before it is used", core::toUtf8(m_scene.filename()));
        }

        if(!index)
        {
            std::filesystem::remove(m_unfinished);
            return;
        }

        for(const std::filesystem::path& file : findFiles(index->folder, k_newEnding))
            replace(file, index->folder / file.stem());

        for(const std::filesystem::path& file : findFiles(index->folder, k_cellExtension))
        {
            const std::optional<CellPlace> place = CellPlace::fromName(core::toUtf8(file.stem()));

            if(!place || !index->cells.contains(*place))
                std::filesystem::remove(file);
        }

        std::error_code error;
        std::filesystem::remove(index->folder, error);

        replace(m_unfinished, m_scene);
    }

    void SceneFolder::forEachFile(size_t count, const std::function<void(size_t)>& work)
    {
        std::vector<std::exception_ptr> errors(count);

        assets::forEachFileInParallel(count, [&](size_t i)
        {
            try
            {
                work(i);
            }
            catch(...)
            {
                errors[i] = std::current_exception();
            }
        });

        for(const std::exception_ptr& error : errors)
        {
            if(error)
                std::rethrow_exception(error);
        }
    }

    std::string SceneFolder::readText(const std::filesystem::path& file)
    {
        std::ifstream stream(file);

        if(!stream)
            throw std::runtime_error(std::format("{} can not be opened", core::toUtf8(file)));

        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    nlohmann::json SceneFolder::readJson(const std::filesystem::path& file)
    {
        const std::string text = readText(file);

        try
        {
            return nlohmann::json::parse(text);
        }
        catch(const std::exception& error)
        {
            throw std::runtime_error(std::format("{}: {}", core::toUtf8(file.filename()), error.what()));
        }
    }

    std::vector<nlohmann::json> SceneFolder::readCellFiles(std::span<const std::filesystem::path> files)
    {
        std::vector<nlohmann::json> cells(files.size());
        forEachFile(files.size(), [&](size_t i) { cells[i] = parseCell(readText(files[i]), core::toUtf8(files[i].filename())); });
        return cells;
    }

    void SceneFolder::addObjects(std::vector<nlohmann::json> cells, nlohmann::json& scene)
    {
        nlohmann::json& entities = scene.at("entities");

        for(nlohmann::json& cell : cells)
        {
            for(nlohmann::json& entity : cell.at("entities"))
                entities.push_back(std::move(entity));
        }
    }

    void SceneFolder::writeText(const std::filesystem::path& file, std::string_view text)
    {
        std::ofstream stream(file);
        stream << text << '\n';
        stream.close();

        if(!stream)
            throw std::filesystem::filesystem_error("write failed", file, std::make_error_code(std::errc::io_error));
    }

    bool SceneFolder::hasText(const std::filesystem::path& file, std::string_view text)
    {
        std::ifstream stream(file);

        if(!stream)
            return false;

        const std::string found{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        return found.size() == text.size() + 1 && found.starts_with(text);
    }

    std::filesystem::path SceneFolder::addEnding(std::filesystem::path file, std::string_view ending)
    {
        file += ending;
        return file;
    }

    std::vector<std::filesystem::path> SceneFolder::findFiles(const std::filesystem::path& folder, std::string_view ending)
    {
        std::vector<std::filesystem::path> files;

        if(!std::filesystem::is_directory(folder))
            return files;

        for(const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder))
        {
            if(entry.path().extension() == ending)
                files.push_back(entry.path());
        }

        std::ranges::sort(files);
        return files;
    }

    void SceneFolder::replace(const std::filesystem::path& source, const std::filesystem::path& target)
    {
        if(!assets::replaceFile(source, target))
            throw std::filesystem::filesystem_error("replacing failed", source, target, std::make_error_code(std::errc::permission_denied));
    }

    std::optional<SceneFolder::Index> SceneFolder::readIndex(const nlohmann::json& main) const
    {
        const auto cells = main.find("cells");

        if(cells == main.end())
            return std::nullopt;

        Index index;

        for(const nlohmann::json& cell : cells->at("list"))
        {
            const auto name = cell.at("name").get<std::string>();
            const std::optional<CellPlace> place = CellPlace::fromName(name);

            if(!place)
                throw std::invalid_argument(std::format("invalid cell name {}", name));

            index.cells.emplace(*place, readInfo(cell));
        }

        const std::filesystem::path named = m_scene.parent_path() / core::fromUtf8(cells->at("folder").get<std::string>()).filename();
        const std::filesystem::path usual = getFolder(1);
        index.folder = isOwnFolder(named) || !std::filesystem::is_directory(usual) ? named : usual;
        return index;
    }

    CellInfo SceneFolder::readInfo(const nlohmann::json& cell)
    {
        const auto readCorner = [](const nlohmann::json& json)
        {
            const auto numbers = json.get<std::array<float, 3>>();
            return math::Vec3(numbers[0], numbers[1], numbers[2]);
        };

        const auto readIds = [](const nlohmann::json& json)
        {
            std::vector<assets::AssetId> ids;

            for(const nlohmann::json& text : json)
            {
                const std::optional<assets::AssetId> id = assets::AssetId::fromString(text.get<std::string>());
                ids.push_back(id ? *id : throw std::invalid_argument("invalid id in the list of cells"));
            }

            return ids;
        };

        CellInfo info;
        info.objectCount = cell.value("objects", size_t{0});
        info.bounds = {readCorner(cell.at("min")), readCorner(cell.at("max"))};
        info.lastOrder = cell.value("lastOrder", 0.0);
        info.heights = cell.value("heights", std::string());

        if(const auto models = cell.find("models"); models != cell.end())
            info.models = readIds(*models);

        if(const auto groups = cell.find("groups"); groups != cell.end())
            info.groups = readIds(*groups);

        return info;
    }

    nlohmann::json SceneFolder::describe(const CellPlace& place, const CellInfo& info)
    {
        const auto writeIds = [](const std::vector<assets::AssetId>& ids)
        {
            nlohmann::json json = nlohmann::json::array();

            for(const assets::AssetId id : ids)
                json.push_back(id.toString());

            return json;
        };

        nlohmann::json json = {{"name", place.getName()}, {"objects", info.objectCount}, {"lastOrder", info.lastOrder}, {"min", assets::toJson(info.bounds.min)}, {"max", assets::toJson(info.bounds.max)}, {"models", writeIds(info.models)}};

        if(info.groups)
            json["groups"] = writeIds(*info.groups);

        if(!info.heights.empty())
            json["heights"] = info.heights;

        return json;
    }

    CellInfo SceneFolder::addPrevious(const CellPlace& place, const CellText& cell, const Index* previous)
    {
        CellInfo info = cell.info;

        if(!previous || cell.knowsBounds)
            return info;

        const auto old = previous->cells.find(place);

        if(old == previous->cells.end())
            return info;

        info.bounds = math::merge(info.bounds, old->second.bounds);

        if(!old->second.heights.empty())
            info.heights = MapTile::fromText(place, old->second.heights, old->second.bounds).toText(info.bounds);

        return info;
    }

    std::filesystem::path SceneFolder::getFolder(size_t number) const
    {
        const std::string name = core::toUtf8(m_scene.stem()) + (number > 1 ? std::format(".{}", number) : std::string());
        return m_scene.parent_path() / core::fromUtf8(name + std::string(k_folderEnding));
    }

    bool SceneFolder::isOwnFolder(const std::filesystem::path& folder) const
    {
        const std::string name = core::toUtf8(folder.stem());
        const std::string scene = core::toUtf8(m_scene.stem());

        if(folder.extension() != k_folderEnding || !name.starts_with(scene))
            return false;

        const std::string number = name.substr(scene.size());
        return number.empty() || (number.size() > 1 && number.front() == '.' && number.find_first_not_of("0123456789", 1) == std::string::npos);
    }

    std::filesystem::path SceneFolder::chooseFolder(const std::optional<Index>& previous) const
    {
        if(previous && isOwnFolder(previous->folder))
            return previous->folder;

        size_t number = 1;

        while(!findFiles(getFolder(number), k_cellExtension).empty())
            ++number;

        return getFolder(number);
    }
} //namespace vlx::engine
