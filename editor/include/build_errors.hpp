#ifndef VLX_EDITOR_BUILD_ERRORS_HPP
#define VLX_EDITOR_BUILD_ERRORS_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    struct BuildError
    {
        std::string file;
        uint32_t line{0};
        std::string text;

        std::string getPlace() const;

        bool operator==(const BuildError&) const = default;
    };

    std::vector<BuildError> readBuildErrors(std::string_view output);
} //namespace vlx::editor

#endif //VLX_EDITOR_BUILD_ERRORS_HPP
