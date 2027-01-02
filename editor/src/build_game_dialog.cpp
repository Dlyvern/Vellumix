#include "build_game_dialog.hpp"

#include "format_bytes.hpp"

#include "engine/game_pack.hpp"
#include "engine/saved_light.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/open_folder.hpp"
#include "vellumix/platform/process.hpp"

#include <format>
#include <optional>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    using engine::GamePacker;
    using engine::SavedLight;

    BuildGameDialog::BuildGameDialog(core::ThreadPool& threadPool, engine::assets::AssetDatabase& database, AssetPictures& pictures, const SceneDocument& document, const SceneShaders& shaders, const engine::script::ScriptRegistry& registry)
        : ui::Dialog("Build Game"), m_threadPool(threadPool), m_database(database), m_document(document), m_shaders(shaders), m_registry(registry)
    {
        constexpr float k_width = 640.0f;
        constexpr float k_contentHeight = 332.0f;
        constexpr float k_nameWidth = 96.0f;
        constexpr float k_gap = 14.0f;

        setWidth(k_width);
        setContentHeight(k_contentHeight);

        onCancelled = [this]
        {
            if(!m_packer)
            {
                close();
                return;
            }

            m_packer->cancel();
            m_close->setEnabled(false);
        };

        m_close = &addButton("Close");
        m_close->onClicked = onCancelled;

        m_openFolder = &addButton("Open Folder");
        m_openFolder->onClicked = [this] { platform::openFolder(m_buildFolder); };

        m_build = &addButton("Build");
        m_build->setStyle(ui::ButtonStyle::Accent);
        m_build->onClicked = [this] { build(); };

        ui::Widget& content = getContent();
        content.setLayout({ui::Direction::Column, k_gap});

        PropertyList& list = content.add<PropertyList>(k_nameWidth);
        m_name = &addText(list, "Name");
        addIcon(list, pictures);
        m_startScene = &addText(list, "Start scene");
        m_scripts = &addText(list, "Scripts");
        m_folder = &addText(list, "Folder");
        m_folder->setElide(ui::Elide::Middle);
        addSavedLight(list);
        addMessages();
        addProgress();
    }

    ui::Label& BuildGameDialog::addText(PropertyList& list, std::string name)
    {
        ui::Label& text = list.addRow(std::move(name)).getContent().add<ui::Label>("");
        text.setElide(ui::Elide::End);
        text.setStretch(1.0f);
        return text;
    }

    void BuildGameDialog::addIcon(PropertyList& list, AssetPictures& pictures)
    {
        PropertyRow& row = list.addRow("Icon");
        row.describe("The picture of the game in Explorer, on the desktop and in the taskbar.");

        m_icon = &row.getContent().add<IconField>(m_threadPool, m_database, pictures);
        m_icon->setStretch(1.0f);
        m_icon->onPicked = [this](engine::assets::AssetId id) { saveIcon(id); };
    }

    void BuildGameDialog::addSavedLight(PropertyList& list)
    {
        PropertyRow& row = list.addRow("Saved light");
        row.describe("The light that the Light Probes have saved on the disk. With it the game starts with finished light, without it the game has to make the light while playing.\nFill Whole Scene on the Light Probes component saves the light of every place.");

        m_includesLight = &row.getContent().add<ui::Checkbox>("Include");
        m_includesLight->setChecked(true);

        m_savedLight = &row.getContent().add<ui::Label>("");
        m_savedLight->setElide(ui::Elide::End);
        m_savedLight->setStretch(1.0f);
    }

    void BuildGameDialog::addMessages()
    {
        constexpr float k_gap = 6.0f;

        m_messages = &getContent().add<ui::Widget>();
        m_messages->setLayout({ui::Direction::Column, k_gap});

#if defined(_WIN32) && defined(VLX_DEBUG)
        m_messages->add<ui::Label>("This is the Debug editor. Its games start only on computers with Visual Studio.").setStyle(ui::TextStyle::Warning);
#endif

        for(ui::Label** label : {&m_note, &m_details, &m_extras, &m_customShaders, &m_warning})
        {
            *label = &m_messages->add<ui::Label>("");
            (*label)->setElide(ui::Elide::End);
        }

        m_details->setStyle(ui::TextStyle::Dim);
        m_extras->setStyle(ui::TextStyle::Dim);
        m_warning->setStyle(ui::TextStyle::Warning);
    }

    void BuildGameDialog::addProgress()
    {
        constexpr float k_gap = 10.0f;

        m_progressArea = &getContent().add<ui::Widget>();
        m_progressArea->setLayout({ui::Direction::Column, k_gap});
        m_progressArea->setVisible(false);

        m_step = &m_progressArea->add<ui::Label>("");
        m_step->setElide(ui::Elide::End);
        m_progress = &m_progressArea->add<ui::ProgressBar>();
    }

    void BuildGameDialog::setScripts(const ProjectScripts* scripts)
    {
        m_projectScripts = scripts;
    }

    void BuildGameDialog::show(project::Project& project)
    {
#ifdef _WIN32
        constexpr const char* k_platformFolder = "Windows";
#else
        constexpr const char* k_platformFolder = "Linux";
#endif

        m_buildFolder = (project.getRoot() / "Builds" / k_platformFolder).make_preferred();
        m_settingsFile = project.getSettingsFile();
        m_project = &project;
        m_name->setText(project.name);
        m_icon->setIcon(engine::assets::AssetId::fromString(project.icon).value_or(engine::assets::AssetId{}));
        m_folder->setText(core::toUtf8(m_buildFolder));
        showStartScene(project);
        showScripts();
        showSavedLight();

        if(m_document.isDefaultScene() && m_document.isModified())
            showMessages("The scene has unsaved changes. Build uses the scene as it was last saved.", ui::TextStyle::Warning, {}, m_lightWarning);
        else
            showMessages("The game shows what the camera of the scene sees. Physics and scripts run in it.", ui::TextStyle::Dim, {}, m_lightWarning);

        updateOpenFolder();
        open();
    }

    void BuildGameDialog::showStartScene(const project::Project& project)
    {
        const std::optional<engine::assets::AssetId> id = engine::assets::AssetId::fromString(project.defaultScene);
        const std::optional<std::filesystem::path> path = id ? m_database.findPath(*id) : std::nullopt;

        m_sceneId = path ? *id : engine::assets::AssetId{};
        m_build->setEnabled(path.has_value());
        m_startScene->setStyle(path ? ui::TextStyle::Normal : ui::TextStyle::Warning);

        if(path)
            m_startScene->setText(core::toUtf8(path->stem()));
        else if(project.defaultScene.empty())
            m_startScene->setText("None. Open a scene and choose File > Set as Default Scene.");
        else
            m_startScene->setText("The default scene of this project is missing.");
    }

    ProjectLibraries::Built BuildGameDialog::showScripts()
    {
        using State = ProjectScripts::State;

        ProjectLibraries::Built scripts = ProjectLibraries::findBuilt(*m_project, platform::getExecutableDirectory() / "sdk");
        m_shownState = m_projectScripts ? m_projectScripts->getState() : State::None;

        if(m_shownState == State::Building)
            scripts = {.problem = "The scripts are being built, this takes a moment."};
        else if(m_shownState == State::Failed)
            scripts = {.problem = "The scripts have errors, see the panel Script Errors."};

        std::string text = scripts.problem;

        for(const std::filesystem::path& file : scripts.files)
            text += (text.empty() ? "" : ", ") + core::toUtf8(file.filename());

        if(!scripts.problem.empty())
            m_scripts->setStyle(ui::TextStyle::Warning);
        else
            m_scripts->setStyle(text.empty() ? ui::TextStyle::Dim : ui::TextStyle::Normal);

        m_scripts->setText(text.empty() ? "This project has no scripts." : std::move(text));
        return scripts;
    }

    void BuildGameDialog::showSavedLight()
    {
        const SavedLight light = SavedLight::find(m_database, m_sceneId);
        const bool isReady = light.state == SavedLight::State::Ready;
        const bool needsFill = isReady ? light.coverage != SavedLight::Coverage::Complete : light.state != SavedLight::State::NoProbes;

        m_lightWarning = needsFill ? "The game makes missing light while playing and can stutter. Press Fill Whole Scene first." : "";
        m_includesLight->setVisible(isReady);
        m_savedLight->setStyle(needsFill ? ui::TextStyle::Warning : ui::TextStyle::Dim);

        switch(light.state)
        {
            case SavedLight::State::NoProbes: m_savedLight->setText("The start scene has no Light Probes."); break;
            case SavedLight::State::Missing: m_savedLight->setText("None yet. Press Fill Whole Scene on the Light Probes."); break;
            case SavedLight::State::Outdated: m_savedLight->setText("Too old for the Light Probes. Press Fill Whole Scene."); break;
            case SavedLight::State::Ready: m_savedLight->setText(describeLight(light)); break;
        }
    }

    void BuildGameDialog::showMessages(std::string note, ui::TextStyle style, std::string details, std::string warning)
    {
        m_note->setStyle(style);
        m_note->setText(std::move(note));
        m_details->setVisible(!details.empty());
        m_details->setText(std::move(details));
        m_warning->setText(std::move(warning));
        showExtras({});
        showCustomShaders({});
    }

    void BuildGameDialog::showExtras(const engine::PackContents& contents)
    {
        std::string text;

        if(contents.farBytes > 0)
            text = std::format("{} far {} ({})", contents.farCellCount, contents.farCellCount == 1 ? "version" : "versions", formatBytes(contents.farBytes));

        if(contents.lightBytes > 0)
            text += std::format("{}saved light ({})", text.empty() ? "" : ", ", formatBytes(contents.lightBytes));

        m_extras->setVisible(!text.empty());
        m_extras->setText(std::move(text));
    }

    void BuildGameDialog::showCustomShaders(const engine::PackContents& contents)
    {
        std::string text;

        if(contents.shaderCount > 0)
            text = std::format("{} custom {} ({})", contents.shaderCount, contents.shaderCount == 1 ? "shader" : "shaders", formatBytes(contents.shaderBytes));

        if(contents.brokenMaterialCount > 0)
            text += std::format("{}{} {} with a broken shader, see the log", text.empty() ? "" : ", ", contents.brokenMaterialCount, contents.brokenMaterialCount == 1 ? "material" : "materials");

        m_customShaders->setStyle(contents.brokenMaterialCount > 0 ? ui::TextStyle::Warning : ui::TextStyle::Dim);
        m_customShaders->setVisible(!text.empty());
        m_customShaders->setText(std::move(text));
    }

    void BuildGameDialog::showProgress(bool visible)
    {
        m_messages->setVisible(!visible);
        m_progressArea->setVisible(visible);
        m_step->setText("");
        m_progress->setValue(0.0f);
        m_close->setText(visible ? "Cancel" : "Close");
        m_close->setEnabled(true);
        m_build->setEnabled(!visible);
        m_icon->setEnabled(!visible);
        requestFocus();
    }

    void BuildGameDialog::updateOpenFolder()
    {
        std::error_code error;
        m_openFolder->setEnabled(std::filesystem::is_directory(m_buildFolder, error));
    }

    void BuildGameDialog::saveIcon(engine::assets::AssetId id)
    {
        const std::string previous = std::exchange(m_project->icon, id.isValid() ? id.toString() : std::string());

        if(project::saveProject(*m_project))
            return;

        m_project->icon = previous;
        showMessages("The project file could not be saved, so the icon counts only until this window closes.", ui::TextStyle::Warning);
    }

    void BuildGameDialog::build()
    {
        const std::optional<GameProgram> program = findGameProgram();

        if(!program)
            return;

        const GameBuild game = prepareGame(*program, m_name->getText(), m_buildFolder);

        if(!game.error.empty())
        {
            showMessages(game.error, ui::TextStyle::Warning);
            return;
        }

        std::filesystem::path pack = game.program;
        pack.replace_extension(engine::GamePack::k_extension);

        const auto materials = engine::script::ScriptMaterials::find(m_registry, m_database);
        m_packer = std::make_unique<GamePacker>(m_threadPool, m_database, GamePacker::Job{m_sceneId, pack, m_includesLight->isChecked(), m_settingsFile, m_project->libraries, m_shaders.getProgramMaker(), materials});
        showProgress(true);
    }

    void BuildGameDialog::update()
    {
        if(isOpen())
        {
            m_icon->update();

            if(m_projectScripts && m_projectScripts->getState() != m_shownState)
                showScripts();
        }

        if(!m_packer)
            return;

        if(m_packer->isBusy())
        {
            m_step->setText(m_packer->getStep());
            m_progress->setValue(m_packer->getFraction());
            return;
        }

        if(m_icon->isLoading())
        {
            m_step->setText("Preparing the icon");
            return;
        }

        const GamePacker::Result result = m_packer->take();
        m_packer.reset();
        showProgress(false);
        finish(result);
        updateOpenFolder();
    }

    void BuildGameDialog::finish(const GamePacker::Result& result)
    {
        if(result.problem != GamePacker::Problem::None)
        {
            showMessages(describeProblem(result), ui::TextStyle::Warning);
            return;
        }

        const std::optional<GameProgram> program = findGameProgram();

        if(!program)
            return;

        const GameBuild game = buildGame(*program, m_name->getText(), m_buildFolder, m_icon->getIcon().pictures);

        if(!game.error.empty())
        {
            showMessages(game.error, ui::TextStyle::Warning);
            return;
        }

        const engine::PackContents& contents = result.contents;
        const std::string note = std::format("{} is ready. Its game data takes {}.", core::toUtf8(game.program.filename()), formatBytes(contents.totalBytes));
        std::string warning = m_icon->isMissing() ? "The game has no icon, its picture could not be read." : game.warning;

        if(warning.empty() && contents.missingCount > 0)
            warning = std::format("Files that the game has to do without: {}. The log names them.", contents.missingCount);

        if(warning.empty())
            warning = m_lightWarning;

        if(contents.hasCamera)
            showMessages(note, ui::TextStyle::Accent, describeContents(contents), warning);
        else
            showMessages("The scene has no camera, so the game can not show it. Add one, save and build again.", ui::TextStyle::Warning, describeContents(contents), warning);

        showExtras(contents);
        showCustomShaders(contents);
    }

    std::string BuildGameDialog::describeProblem(const GamePacker::Result& result) const
    {
        switch(result.problem)
        {
            case GamePacker::Problem::Cancelled: return "The build was cancelled. An older build stays as it was.";
            case GamePacker::Problem::SceneUnreadable: return "The start scene could not be read. The log says why.";
            case GamePacker::Problem::DiskFull: return std::format("Not enough room on drive {}. The game needs {}, only {} are free.", core::toUtf8(m_buildFolder.root_name()), formatBytes(result.neededBytes), formatBytes(result.freeBytes));
            default: return "The game data could not be written. The log says why.";
        }
    }

    std::string BuildGameDialog::describeContents(const engine::PackContents& contents)
    {
        return std::format("{} {} ({}), {} {} ({}), {} {}", contents.modelCount, contents.modelCount == 1 ? "model" : "models", formatBytes(contents.modelBytes), contents.textureCount,
            contents.textureCount == 1 ? "texture" : "textures", formatBytes(contents.textureBytes), contents.materialCount, contents.materialCount == 1 ? "material" : "materials");
    }

    std::string BuildGameDialog::describeLight(const SavedLight& light)
    {
        const std::string size = formatBytes(light.bytes);

        switch(light.coverage)
        {
            case SavedLight::Coverage::NeverFilled: return std::format("{} places ({}), not the whole scene", light.placeCount, size);
            case SavedLight::Coverage::SceneChanged: return std::format("{} places ({}), the scene changed since then", light.placeCount, size);
            case SavedLight::Coverage::PlacesMissing: return std::format("{} of {} places are missing ({})", light.missingCount, light.neededCount, size);
            default: return std::format("{} places, {}", light.placeCount, size);
        }
    }

    std::optional<GameProgram> BuildGameDialog::findGameProgram()
    {
        ProjectLibraries::Built scripts = showScripts();

        if(!scripts.problem.empty())
        {
            showMessages("The game was not built, its scripts are not ready.", ui::TextStyle::Warning);
            return std::nullopt;
        }

        return GameProgram{platform::getExecutableDirectory() / VLX_EDITOR_GAME_FILE, {VLX_EDITOR_GAME_LIBRARIES}, std::move(scripts.files)};
    }
} //namespace vlx::editor
