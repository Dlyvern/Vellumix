#ifndef VLX_ENGINE_SCENE_FOLDER_HPP
#define VLX_ENGINE_SCENE_FOLDER_HPP

#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"
#include "engine/scene_text.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine
{
    class SceneFolder
    {
    public:
        static constexpr std::string_view k_cellExtension = ".vlxcell";

        struct Main
        {
            nlohmann::json json;
            std::filesystem::path folder;
            std::map<CellPlace, CellInfo> cells;
            nlohmann::json unknown;
        };

        struct KeptCells
        {
            std::filesystem::path folder;
            std::map<CellPlace, CellInfo> cells;
        };

        explicit SceneFolder(std::filesystem::path scene);
        static std::string getFileName(const CellPlace& place);
        static nlohmann::json parseCell(std::string_view text, const std::string& name);

        nlohmann::json read() const;
        Main readMain() const;
        std::vector<nlohmann::json> readCells(const Main& main, std::span<const CellPlace> places) const;
        size_t write(const SceneText& text, const KeptCells& kept = {}) const;
        void finishSaving() const;

    private:
        struct Index
        {
            std::filesystem::path folder;
            std::map<CellPlace, CellInfo> cells;
        };

        static void forEachFile(size_t count, const std::function<void(size_t)>& work);
        static std::string readText(const std::filesystem::path& file);
        static nlohmann::json readJson(const std::filesystem::path& file);
        static std::vector<nlohmann::json> readCellFiles(std::span<const std::filesystem::path> files);
        static void addObjects(std::vector<nlohmann::json> cells, nlohmann::json& scene);
        static void writeText(const std::filesystem::path& file, std::string_view text);
        static bool hasText(const std::filesystem::path& file, std::string_view text);
        static std::filesystem::path addEnding(std::filesystem::path file, std::string_view ending);
        static std::vector<std::filesystem::path> findFiles(const std::filesystem::path& folder, std::string_view ending);
        static void replace(const std::filesystem::path& source, const std::filesystem::path& target);

        std::optional<Index> readIndex(const nlohmann::json& main) const;
        static CellInfo readInfo(const nlohmann::json& cell);
        static nlohmann::json describe(const CellPlace& place, const CellInfo& info);
        static CellInfo addPrevious(const CellPlace& place, const CellText& cell, const Index* previous);

        std::filesystem::path getFolder(size_t number) const;
        bool isOwnFolder(const std::filesystem::path& folder) const;
        std::filesystem::path chooseFolder(const std::optional<Index>& previous) const;

        std::filesystem::path m_scene;
        std::filesystem::path m_unfinished;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_FOLDER_HPP
