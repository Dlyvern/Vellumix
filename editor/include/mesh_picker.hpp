#ifndef VLX_EDITOR_MESH_PICKER_HPP
#define VLX_EDITOR_MESH_PICKER_HPP

#include "list_picker.hpp"

#include "engine/asset_store.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class MeshPicker : public ListPicker
    {
    public:
        explicit MeshPicker(engine::AssetStore& assets);

        static std::string getName(const engine::Mesh* mesh);

        void setMesh(engine::MeshId mesh);

        std::function<void(engine::MeshId)> onPicked;

    protected:
        void fill() override;
        void pick(size_t index) override;

    private:
        void addMesh(engine::MeshId id, std::string name);

        engine::AssetStore& m_assets;
        engine::MeshId m_mesh;
        std::vector<engine::MeshId> m_meshes;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MESH_PICKER_HPP
