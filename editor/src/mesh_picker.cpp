#include "mesh_picker.hpp"

#include "vellumix/ui/tree_view.hpp"

#include <utility>

namespace vlx::editor
{
    MeshPicker::MeshPicker(engine::AssetStore& assets) : ListPicker("Search meshes..."), m_assets(assets)
    {
    }

    std::string MeshPicker::getName(const engine::Mesh* mesh)
    {
        if(!mesh)
            return "None";

        return mesh->name.empty() ? "(unnamed)" : mesh->name;
    }

    void MeshPicker::setMesh(engine::MeshId mesh)
    {
        m_mesh = mesh;
    }

    void MeshPicker::fill()
    {
        m_meshes.clear();

        addMesh({}, getName(nullptr));
        m_assets.eachMesh([this](engine::MeshId id, const engine::Mesh& mesh)
        {
            if(!mesh.isTerrain)
                addMesh(id, getName(&mesh));
        });
    }

    void MeshPicker::pick(size_t index)
    {
        m_mesh = m_meshes[index];

        if(onPicked)
            onPicked(m_mesh);
    }

    void MeshPicker::addMesh(engine::MeshId id, std::string name)
    {
        addItem(std::move(name), id == m_mesh).setDim(!id.valid());
        m_meshes.push_back(id);
    }
} //namespace vlx::editor
