#include "material_slots.hpp"

#include "icons.hpp"
#include "material_picker.hpp"

#include "engine/components/own_materials.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/terrain.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/button.hpp"

#include <unordered_set>

namespace vlx::editor
{
    using engine::components::OwnMaterials;
    using engine::components::StaticMesh;

    MaterialSlots::MaterialSlots(SceneSelection& selection, const engine::AssetStore& assets, engine::ModelLoader& models, const engine::assets::AssetDatabase& database, AssetPictures& pictures) : m_selection(selection), m_assets(assets), m_models(models), m_database(database), m_pictures(pictures), m_entity(selection.getEntity())
    {
        setLayout({ui::Direction::Column});
    }

    void MaterialSlots::update()
    {
        const StaticMesh* staticMesh = getEntity().get<StaticMesh>();
        const engine::MeshId mesh = staticMesh ? staticMesh->mesh : engine::MeshId{};

        if(mesh != m_mesh)
            showMesh(mesh);

        if(m_list)
            m_list->update();
    }

    bool MaterialSlots::isEmpty() const
    {
        return m_list == nullptr;
    }

    void MaterialSlots::showMesh(engine::MeshId id)
    {
        constexpr float k_nameWidth = 104.0f;

        if(m_list)
            m_list->deleteLater();

        m_mesh = id;
        m_list = nullptr;

        const engine::Mesh* mesh = m_assets.get(id);

        if(!mesh)
            return;

        const bool isMadeByEngine = mesh->primitive != engine::Primitive::None || mesh->isTerrain;
        std::unordered_set<std::string> names;
        m_list = &add<PropertyList>(k_nameWidth);

        for(const engine::MeshSection& section : mesh->sections)
        {
            const engine::Material* material = m_assets.get(section.material);

            if(!material || !names.insert(material->name).second)
                continue;

            if(isMadeByEngine)
                addRow({section.material, material->name, "Material", "", "Default", "Back to the default material"});
            else
                addRow({section.material, material->name, material->name, "This part of the model is called " + material->name, "From the model", "Back to the material of the model"});
        }

        if(mesh->isTerrain)
            addRow({{}, std::string(engine::components::Terrain::k_steepMaterial), "Steep material", "The material for steep places, for example rock.\nIt follows the ground by itself. Steep angle says where it starts.\nA material made with own boxes shows only its plain values here.", "None", "No own material for steep places"});
    }

    void MaterialSlots::addRow(const Slot& slot)
    {
        constexpr float k_buttonSize = 28.0f;

        PropertyRow& row = m_list->addRow(slot.label);
        row.shortenName();
        row.describe(slot.hint);

        ui::Widget& content = row.getContent();

        auto& choice = content.add<ui::Button>("");
        choice.setStretch(1.0f);

        auto& picker = choice.add<MaterialPicker>(m_database, m_pictures);
        picker.onPicked = [this, slot](const std::filesystem::path& file) { choose(slot, file); };

        choice.onClicked = [this, slot, &picker]
        {
            picker.setFile(findFile(slot));
            picker.openBelow();
        };

        auto& open = content.add<ui::Button>("");
        open.setIcon(icons::drawMaterial);
        open.setSize({k_buttonSize, 0.0f});
        open.onClicked = [this, slot]
        {
            if(const std::optional<std::filesystem::path> file = findFile(slot); file && onOpened)
                onOpened(*file);
        };

        auto& back = content.add<ui::Button>("");
        back.setIcon(icons::drawReset);
        back.setSize({k_buttonSize, 0.0f});
        back.setTooltip(slot.resetHint);
        back.onClicked = [this, name = slot.name] { reset(name); };

        row.onUpdate = [this, slot, &choice, &picker, &open, &back]
        {
            const bool hasFile = findFile(slot).has_value();
            picker.update();

            choice.setText(getText(slot));
            choice.setTooltip(choice.getText() + "\nClick to use another material for this object only");
            open.setEnabled(hasFile);
            open.setTooltip(hasFile ? "Open in the material editor.\nA change there counts for every object with this material." : "This material has no file that can be opened");
            back.setVisible(findChoice(slot.name) != nullptr);
        };
    }

    engine::Entity MaterialSlots::getEntity() const
    {
        return m_entity == m_selection.getEntity() ? m_entity : engine::Entity{};
    }

    const engine::assets::AssetReference* MaterialSlots::findChoice(const std::string& name) const
    {
        const OwnMaterials* materials = getEntity().get<OwnMaterials>();
        return materials ? materials->find(name) : nullptr;
    }

    std::optional<std::filesystem::path> MaterialSlots::findFile(const Slot& slot) const
    {
        const engine::assets::AssetReference* choice = findChoice(slot.name);
        return choice ? m_database.findPath(*choice) : findModelFile(slot);
    }

    std::optional<std::filesystem::path> MaterialSlots::findModelFile(const Slot& slot) const
    {
        const engine::Material* material = m_assets.get(slot.modelMaterial);
        return material ? m_database.findPath(material->source) : std::nullopt;
    }

    std::string MaterialSlots::getText(const Slot& slot) const
    {
        if(const std::optional<std::filesystem::path> file = findFile(slot))
            return core::toUtf8(file->stem());

        if(const engine::assets::AssetReference* choice = findChoice(slot.name))
            return "Missing: " + core::toUtf8(core::fromUtf8(choice->lastPath).stem());

        return slot.emptyText;
    }

    void MaterialSlots::choose(const Slot& slot, const std::filesystem::path& file)
    {
        if(findModelFile(slot) == file)
        {
            reset(slot.name);
            return;
        }

        engine::Entity entity = getEntity();

        if(!entity.isValid())
            return;

        const engine::assets::AssetReference reference = m_database.makeReference(file);

        if(!m_assets.findMaterial(reference.asset).valid())
            m_models.loadInBackground(file);

        OwnMaterials* materials = entity.get<OwnMaterials>();
        (materials ? *materials : entity.add<OwnMaterials>()).set(slot.name, reference);
    }

    void MaterialSlots::reset(const std::string& name)
    {
        engine::Entity entity = getEntity();
        OwnMaterials* materials = entity.get<OwnMaterials>();

        if(!materials)
            return;

        materials->reset(name);

        if(materials->isEmpty())
            entity.remove<OwnMaterials>();
    }
} //namespace vlx::editor
