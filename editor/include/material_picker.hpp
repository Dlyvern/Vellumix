#ifndef VLX_EDITOR_MATERIAL_PICKER_HPP
#define VLX_EDITOR_MATERIAL_PICKER_HPP

#include "file_picker.hpp"

namespace vlx::editor
{
    class MaterialPicker : public FilePicker
    {
    public:
        explicit MaterialPicker(const engine::assets::AssetDatabase& database);

    protected:
        std::vector<std::filesystem::path> findFiles(const engine::assets::AssetDatabase& database) const override;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_PICKER_HPP
