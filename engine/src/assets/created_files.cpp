#include "engine/assets/created_files.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <fstream>
#include <ranges>
#include <system_error>

namespace vlx::engine::assets
{
    CreatedFiles::~CreatedFiles()
    {
        remove();
    }

    void CreatedFiles::add(const std::filesystem::path& file)
    {
        m_paths.push_back(file);
    }

    bool CreatedFiles::createFolder(const std::filesystem::path& folder)
    {
        std::error_code error;

        if(std::filesystem::is_directory(folder, error))
            return true;

        if(!folder.has_relative_path() || !createFolder(folder.parent_path()))
            return false;

        if(!std::filesystem::create_directory(folder, error))
        {
            VLX_ERROR("Failed to create the folder {}: {}", core::toUtf8(folder), error.message());
            return false;
        }

        add(folder);
        return true;
    }

    bool CreatedFiles::copyFile(const std::filesystem::path& from, const std::filesystem::path& to)
    {
        add(to);

        std::error_code error;

        if(std::filesystem::copy_file(from, to, error))
            return true;

        VLX_ERROR("Failed to copy {} to {}: {}", core::toUtf8(from), core::toUtf8(to), error.message());
        return false;
    }

    bool CreatedFiles::writeFile(std::span<const std::byte> bytes, const std::filesystem::path& to)
    {
        add(to);

        std::ofstream stream(to, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        stream.close();

        if(stream)
            return true;

        VLX_ERROR("Failed to write {}", core::toUtf8(to));
        return false;
    }

    void CreatedFiles::keep()
    {
        m_paths.clear();
    }

    void CreatedFiles::remove()
    {
        for(const std::filesystem::path& path : m_paths | std::views::reverse)
        {
            std::error_code error;
            std::filesystem::remove(path, error);
        }

        m_paths.clear();
    }
} //namespace vlx::engine::assets
