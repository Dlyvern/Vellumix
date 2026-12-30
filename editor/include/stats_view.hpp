#ifndef VLX_EDITOR_STATS_VIEW_HPP
#define VLX_EDITOR_STATS_VIEW_HPP

#include "stats_data.hpp"

#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/progress_bar.hpp"
#include "vellumix/ui/widget.hpp"

#include <string>
#include <vector>

namespace vlx::editor
{
    class StatsView : public ui::Widget
    {
    public:
        StatsView(StatsData& data, const ui::Font& titleFont);

        void update();

    private:
        class FrameGraph;
        class ZoneList;

        static ui::Widget& addRow(ui::Widget& parent, std::string name);
        static ui::Label& addValue(ui::Widget& parent, std::string name);

        void addTimes(ui::Widget& parent, const ui::Font& titleFont);
        void addZones(ui::Widget& parent);
        void addMemory(ui::Widget& parent);
        void addRendering(ui::Widget& parent);
        void addScene(ui::Widget& parent);

        void showTimes();
        void showZones();
        void showMemory();
        void showRendering();
        void showScene();

        StatsData& m_data;

        ui::Label* m_frameTime{nullptr};
        ui::Label* m_frameRate{nullptr};
        ui::Label* m_hitches{nullptr};
        FrameGraph* m_graph{nullptr};
        ui::Label* m_percentiles{nullptr};
        ui::Label* m_cpuWork{nullptr};
        ui::Label* m_waiting{nullptr};
        ui::Label* m_waits{nullptr};

        ZoneList* m_cpuZones{nullptr};
        ZoneList* m_gpuZones{nullptr};
        ui::Label* m_gpuNote{nullptr};

        ui::Label* m_workingSet{nullptr};
        ui::Label* m_privateBytes{nullptr};
        ui::Widget* m_heapList{nullptr};
        std::vector<ui::ProgressBar*> m_heaps;
        ui::Label* m_budgetNote{nullptr};
        ui::Label* m_allocations{nullptr};
        ui::Label* m_modelTextures{nullptr};

        ui::Label* m_passes{nullptr};
        ui::Label* m_drawCalls{nullptr};
        ui::Label* m_pipelineBinds{nullptr};
        ui::Label* m_frameMemory{nullptr};
        ui::Label* m_textures{nullptr};
        ui::Label* m_buffers{nullptr};
        ui::Label* m_pipelines{nullptr};

        ui::Label* m_entities{nullptr};
        ui::Label* m_staticMeshes{nullptr};
        ui::Label* m_visibleObjects{nullptr};
        ui::Label* m_shadowCasters{nullptr};
        ui::Label* m_lights{nullptr};
        ui::Label* m_shadowedLights{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_STATS_VIEW_HPP
