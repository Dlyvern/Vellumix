#ifndef VLX_EDITOR_MATERIAL_DOCUMENT_HPP
#define VLX_EDITOR_MATERIAL_DOCUMENT_HPP

#include "history/history.hpp"
#include "material_graph.hpp"

#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace vlx::editor
{
    class MaterialDocument
    {
    public:
        struct Glow
        {
            static constexpr float k_strongest = 1000.0f;

            math::Vec3 color{1.0f};
            float strength{0.0f};
        };

        MaterialDocument() = default;
        MaterialDocument(const MaterialDocument&) = delete;
        MaterialDocument& operator=(const MaterialDocument&) = delete;

        bool open(const engine::assets::MaterialPath& path);
        bool refresh(const engine::assets::MaterialPath& path);
        bool save();

        void changeValue(uint32_t box, const engine::assets::ShaderValue& value);
        void resetValue(uint32_t box);
        void change(std::string_view label, const engine::assets::MaterialFile& material);
        void setGlow(const Glow& glow);
        void addColorNode();
        void setTexture(MaterialNode node, const engine::assets::AssetReference& texture);
        void remove(MaterialNode node);
        void endFrame(bool interacting);

        const std::filesystem::path& getPath() const;
        std::string getName() const;
        const engine::assets::MaterialFile& getMaterial() const;
        const engine::assets::MaterialFile& getSaved() const;
        const Glow& getGlow() const;
        MaterialGraph getGraph() const;
        history::History& getHistory();
        uint64_t getRevision() const;

        bool isOpen() const;
        bool isChild() const;
        bool isChanged(uint32_t box) const;
        bool hasChanges() const;
        bool hasColorNode() const;
        bool canRemove(MaterialNode node) const;

    private:
        class StateChange;

        struct State
        {
            engine::assets::MaterialFile material;
            bool colorNode{false};
        };

        static void adaptValues(State& state, MaterialNode changedTexture);
        void setState(const State& state, std::string_view label);
        void apply(const State& state);
        void readParent(const std::filesystem::path& path);
        engine::assets::MaterialFile followParent(const engine::assets::MaterialFile& material) const;
        const engine::assets::ShaderNode* findBox(uint32_t box) const;

        std::filesystem::path m_path;
        engine::assets::MaterialFile m_parent;
        engine::assets::MaterialFile m_saved;
        State m_state;
        Glow m_glow;
        history::History m_history;
        uint64_t m_revision{0};
        bool m_open{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_DOCUMENT_HPP
