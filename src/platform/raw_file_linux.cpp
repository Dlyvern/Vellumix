#include "raw_file.hpp"

#include <fcntl.h>
#include <unistd.h>

namespace vlx::platform
{
    RawFile::~RawFile()
    {
        if(isOpen())
            close(static_cast<int>(m_file));
    }

    bool RawFile::create(const std::filesystem::path& path)
    {
        if(isOpen())
            return false;

        m_file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        return isOpen();
    }

    bool RawFile::isOpen() const
    {
        return m_file != k_closed;
    }

    void RawFile::writeAt(uint64_t offset, std::string_view text)
    {
        while(isOpen() && !text.empty())
        {
            const ssize_t written = pwrite(static_cast<int>(m_file), text.data(), text.size(), static_cast<off_t>(offset));

            if(written <= 0)
                return;

            text.remove_prefix(static_cast<size_t>(written));
            offset += static_cast<uint64_t>(written);
        }
    }
} //namespace vlx::platform
