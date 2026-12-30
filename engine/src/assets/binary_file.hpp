#ifndef VLX_ENGINE_ASSETS_BINARY_FILE_HPP
#define VLX_ENGINE_ASSETS_BINARY_FILE_HPP

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace vlx::engine::assets
{
    uint64_t addToChecksum(uint64_t checksum, const void* data, size_t size);

    struct FileStamp
    {
        uint64_t size{0};
        int64_t time{0};

        bool operator==(const FileStamp&) const = default;
    };

    std::optional<FileStamp> readFileStamp(const std::filesystem::path& path);

    size_t removeOutdatedFiles(const std::filesystem::path& directory, const std::function<bool(const std::filesystem::path&)>& isOutdated);

    class BinaryWriter
    {
    public:
        explicit BinaryWriter(const std::filesystem::path& path);
        explicit BinaryWriter(std::vector<std::byte>& bytes);
        ~BinaryWriter();
        BinaryWriter(const BinaryWriter&) = delete;
        BinaryWriter& operator=(const BinaryWriter&) = delete;

        template<typename T>
        void write(const T& value)
        {
            static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
            writeBytes(&value, sizeof(T));
        }

        template<typename T>
        void writeArray(std::span<const T> values)
        {
            writeCount(values.size());
            writeValues(values);
        }

        template<typename T>
        void writeValues(std::span<const T> values)
        {
            static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
            writeBytes(values.data(), values.size_bytes());
        }

        void writeCount(size_t count);
        void writeText(std::string_view text);
        void writeChecksum();

        bool isGood() const;
        bool finish();

    private:
        void writeBytes(const void* data, size_t size);

        std::filesystem::path m_path;
        std::filesystem::path m_temporary;
        std::ofstream m_stream;
        std::vector<std::byte>* m_bytes{nullptr};
        uint64_t m_checksum{0};
        bool m_finished{false};
    };

    class BinaryReader
    {
    public:
        explicit BinaryReader(const std::filesystem::path& path);
        explicit BinaryReader(std::span<const std::byte> bytes);

        template<typename T>
        T read()
        {
            static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);

            T value{};
            readBytes(&value, sizeof(T));
            return value;
        }

        template<typename T>
        std::vector<T> readArray()
        {
            return readValues<T>(readCount(sizeof(T)));
        }

        template<typename T>
        std::vector<T> readValues(size_t count)
        {
            static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);

            std::vector<T> values(count);
            readBytes(values.data(), values.size() * sizeof(T));
            return values;
        }

        size_t readCount(size_t elementSize);
        std::string readText();
        bool readChecksum();
        void skip(uint64_t size);

        bool isGood() const;
        float getReadShare() const;
        uint64_t getPosition() const;
        bool finish();

    private:
        void readBytes(void* data, size_t size);
        bool copyNext(void* data, size_t size);

        std::ifstream m_stream;
        std::optional<std::span<const std::byte>> m_bytes;
        uint64_t m_size{0};
        uint64_t m_remaining{0};
        uint64_t m_checksum{0};
        bool m_good{false};
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_BINARY_FILE_HPP
