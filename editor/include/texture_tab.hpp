#ifndef VLX_EDITOR_TEXTURE_TAB_HPP
#define VLX_EDITOR_TEXTURE_TAB_HPP

#include "texture_document.hpp"
#include "texture_window.hpp"

#include "vellumix/ui/dock_area.hpp"

#include <filesystem>
#include <functional>

namespace vlx::editor
{
    class TextureTab
    {
    public:
        TextureTab(const TextureWindowDesc& desc, ui::DockArea& dock, ui::DockPanel& viewport);
        TextureTab(const TextureTab&) = delete;
        TextureTab& operator=(const TextureTab&) = delete;

        void open(const std::filesystem::path& texture);
        void update();
        void endFrame(bool interacting);

        TextureDocument* getDocument() const;
        bool isVisible() const;
        bool containsFocus() const;

        std::function<void()> onTextureChanged;

    private:
        void addPanel();

        TextureWindowDesc m_desc;
        ui::DockArea& m_dock;
        ui::DockPanel& m_viewport;
        ui::DockPanel* m_panel{nullptr};
        TextureWindow* m_window{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_TEXTURE_TAB_HPP
