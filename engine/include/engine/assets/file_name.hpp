#ifndef VLX_ENGINE_ASSETS_FILE_NAME_HPP
#define VLX_ENGINE_ASSETS_FILE_NAME_HPP

#include <string>
#include <string_view>

namespace vlx::engine::assets
{
    std::string toFileName(std::string_view name);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_FILE_NAME_HPP
