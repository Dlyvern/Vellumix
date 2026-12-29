#ifndef VLX_EDITOR_TEXTURE_PICKER_HPP
#define VLX_EDITOR_TEXTURE_PICKER_HPP

#include "file_picker.hpp"

namespace vlx::editor
{
    class TexturePicker : public FilePicker
    {
    public:
        explicit TexturePicker(const engine::assets::AssetDatabase& database);

    protected:
        std::vector<std::filesystem::path> findFiles(const engine::assets::AssetDatabase& database) const override;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_TEXTURE_PICKER_HPP
