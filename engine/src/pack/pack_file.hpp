#ifndef VLX_ENGINE_PACK_PACK_FILE_HPP
#define VLX_ENGINE_PACK_PACK_FILE_HPP

#include "assets/binary_file.hpp"

#include "engine/streaming/stream_queue.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine
{
    struct PackPlace
    {
        uint64_t offset{0};
        uint64_t size{0};
    };

    using PackPlaces = std::map<std::string, PackPlace, std::less<>>;

    class PackWriter
    {
    public:
        explicit PackWriter(const std::filesystem::path& path);

        void add(std::string name, std::span<const std::byte> bytes);
        bool finish();

        bool isGood() const;
        uint64_t getSize() const;

    private:
        assets::BinaryWriter m_writer;
        PackPlaces m_places;
        uint64_t m_size{0};
    };

    class PackFile
    {
    public:
        static std::optional<PackFile> open(const std::filesystem::path& path);

        std::optional<FilePlace> find(std::string_view name) const;
        std::vector<std::byte> read(std::string_view name) const;
        const PackPlaces& getPlaces() const;

    private:
        std::filesystem::path m_path;
        PackPlaces m_places;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PACK_PACK_FILE_HPP
