#ifndef VLX_EDITOR_MATERIAL_PICKER_HPP
#define VLX_EDITOR_MATERIAL_PICKER_HPP

#include "file_picker.hpp"

namespace vlx::editor
{
    class MaterialPicker : public FilePicker
    {
    public:
        MaterialPicker(const engine::assets::AssetDatabase& database, AssetPictures& pictures);

    protected:
        std::vector<std::filesystem::path> findFiles(const engine::assets::AssetDatabase& database) const override;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_PICKER_HPP
