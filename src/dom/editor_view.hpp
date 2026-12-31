/*
 * Owner: RexTool
 * Description: Editor view component for RexTool. Handles the display and interaction of the text editor within the UI.
 */

#ifndef EDITOR_VIEW_HPP
#define EDITOR_VIEW_HPP

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <ftxui/dom/elements.hpp>

struct DrawerItem {
    std::int64_t id = 0;
    std::string title;
    std::string detail;
};

struct TabItem {
    int id = 0;
    std::string title;
    bool active = false;
    bool modified = false;
};

enum class ExplorerKind {
    File,
    DbNote,
};

struct ExplorerItem {
    ExplorerKind kind = ExplorerKind::File;
    std::int64_t noteId = 0;
    std::filesystem::path filePath;
    std::string label;
    std::string subtitle;
    bool active = false;
};

enum class ActiveDrawer {
    None,
    Ai,
    Notes,
    Search,
    Help,
};

struct WorkspaceViewState {
    bool insertMode = false;
    std::string title = "Untitled";
    std::optional<std::string> commandText = std::nullopt;
    bool modified = false;
    std::string statusMessage;
    int line = 1;
    int column = 1;
    int noteCount = 0;
    std::string aiProviderLabel = "off";
    std::string voiceStatusLabel = "ready";
    bool voiceActive = false;

    // Multi-file open buffer tabs
    std::vector<TabItem> tabs;

    // Left VS Code-style Explorer sidebar
    bool showSidebar = true;
    bool sidebarFocused = false;
    std::string workspaceDirLabel;
    std::string databasePathLabel;
    std::vector<ExplorerItem> explorerItems;
    int explorerSelected = 0;

    ftxui::Element mascotHeader;
    ActiveDrawer drawer = ActiveDrawer::None;

    // AI / Voice drawer state
    std::string aiQuestion;
    std::string aiAnswer;
    std::vector<std::string> aiCitedNotes;
    bool aiBusy = false;
    bool aiInputFocused = false;
    ftxui::Element aiInputElement;

    // Notes / Search drawer state
    std::string drawerTitle;
    std::vector<DrawerItem> drawerItems;
    int drawerSelected = 0;
};

ftxui::Element createLine(const std::string& content);
ftxui::Element renderEditorView(
    ftxui::Element body,
    bool insertMode,
    std::string title = "Untitled",
    const std::optional<std::string>& commandText = std::nullopt,
    bool modified = false,
    const std::string& statusMessage = "");

ftxui::Element showTitleRow(std::string title, bool modified = false);
ftxui::Element showStatusRow(
    bool insertMode,
    const std::optional<std::string>& commandText = std::nullopt,
    const std::string& statusMessage = "");

ftxui::Element renderWorkspaceView(
    ftxui::Element body,
    const WorkspaceViewState& state);

#endif
