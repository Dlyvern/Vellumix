#ifndef VLX_EDITOR_SETTINGS_DIALOG_HPP
#define VLX_EDITOR_SETTINGS_DIALOG_HPP

#include "editor_settings.hpp"
#include "property_list.hpp"
#include "setting_row.hpp"

#include "engine/scene_renderer.hpp"

#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class SettingsDialog : public ui::Dialog
    {
    public:
        SettingsDialog(EditorSettings& settings, const gpu::Device& device, const gpu::Swapchain& swapchain, const ui::Font& font, const ui::Font& titleFont);

        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);
        void show();
        void update();

        std::function<void()> onDisplayChanged;
        std::function<void()> onChanged;
        std::function<void(const std::string& gpu)> onRestartNeeded;

    protected:
        void onDraw(ui::Canvas& canvas) override;

    private:
        enum class Page
        {
            Display,
            Quality,
            SceneLook,
            LightProbes,
            Debugging
        };

        struct Entry
        {
            SettingRow* row{nullptr};
            Page page{Page::Display};
        };

        struct Preset
        {
            const char* name{""};
            engine::Upscaling upscaling{engine::Upscaling::Off};
            uint32_t shadowResolution{0};
            uint32_t localShadowResolution{0};
            engine::SoftSunQuality softSun{engine::SoftSunQuality::High};
            engine::ContactShadowQuality contactShadows{engine::ContactShadowQuality::High};
            engine::AmbientOcclusionQuality occlusion{engine::AmbientOcclusionQuality::High};
            engine::ReflectionQuality reflections{engine::ReflectionQuality::High};
            engine::BouncedLightQuality bouncedLight{engine::BouncedLightQuality::High};
            engine::CloudQuality clouds{engine::CloudQuality::High};
            engine::FogQuality fog{engine::FogQuality::High};
            engine::WindShadowQuality windShadows{engine::WindShadowQuality::High};
            engine::DetailLevel detail{engine::DetailLevel::Full};
        };

        template<typename T>
        using Field = T& (*)(EditorSettings&);

        void addPresets(ui::Widget& parent);
        void addDisplay();
        void addGpu();
        void addQuality();
        void addSceneLook();
        void addLightProbes();
        void addDebugging();

        SettingRow& addRow(Page page, std::string name, std::string description);
        SettingRow& addStatus(Page page, std::string name, std::string description, std::function<std::string()> getText);
        SettingRow& addToggle(Page page, std::string name, std::string description, Field<bool> field);

        template<typename T>
        SettingRow& addNumber(Page page, std::string name, std::string description, NumberStyle style, Field<T> field);

        template<typename T>
        SettingRow& addChoice(Page page, std::string name, std::string description, std::vector<T> values, std::string suffix, Field<T> field);

        template<typename E>
        SettingRow& addOptions(Page page, std::string name, std::string description, std::vector<std::string> options, Field<E> field);

        template<typename T>
        void bind(SettingRow& row, Field<T> field);

        void showRows();
        void showPresets();
        void applyPreset(const Preset& preset);
        bool isCurrent(const Preset& preset) const;
        void reportChange();

        engine::SceneRenderer::Stats getStats() const;
        std::string describeProbes() const;
        std::string describeProbeCache() const;

        static const std::array<Preset, 4> k_presets;

        EditorSettings& m_settings;
        EditorSettings m_defaults;
        const gpu::Device& m_device;
        const gpu::Swapchain& m_swapchain;
        const ui::Font& m_font;
        const engine::SceneRenderer* m_sceneRenderer{nullptr};

        std::vector<Entry> m_entries;
        Page m_page{Page::Quality};
        bool m_searching{false};
        bool m_showsAdvanced{false};

        ui::TextField* m_search{nullptr};
        ui::TreeView* m_pages{nullptr};
        ui::Label* m_heading{nullptr};
        ui::Label* m_note{nullptr};
        ui::Button* m_resetPage{nullptr};
        ui::Widget* m_presetBar{nullptr};
        std::array<ui::Button*, 4> m_presetButtons{};
        ui::Label* m_customPreset{nullptr};
        ui::ScrollArea* m_area{nullptr};
        ui::Label* m_empty{nullptr};
        ui::Widget* m_advancedArea{nullptr};
        ui::Button* m_advanced{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SETTINGS_DIALOG_HPP
