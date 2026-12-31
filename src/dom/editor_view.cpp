/*
 * Owner: RexTool
 * Description: Editor view component for RexTool. Handles the display and interaction of the text editor within the UI.
 */

#include "dom/editor_view.hpp"

#include <algorithm>
#include <utility>

#include <ftxui/dom/elements.hpp>

using namespace ftxui;

namespace {

// Futuristic, restrained cyber-terminal palette.
const Color kCyan = Color::RGB(34, 211, 238);
const Color kEmerald = Color::RGB(52, 211, 153);
const Color kAmber = Color::RGB(251, 191, 36);
const Color kViolet = Color::RGB(167, 139, 250);
const Color kSlateDim = Color::RGB(100, 116, 139);
const Color kSlateMuted = Color::RGB(148, 163, 184);
const Color kBorderInactive = Color::RGB(51, 65, 85);

std::string truncateMiddle(std::string_view text, std::size_t maxLen) {
    if (text.size() <= maxLen || maxLen < 6) {
        return std::string(text);
    }
    const std::size_t tail = maxLen - 3;
    return "..." + std::string(text.substr(text.size() - tail));
}

Element renderSidebar(const WorkspaceViewState& state) {
    const Color borderColor = state.sidebarFocused ? kCyan : kBorderInactive;
    const Color headerColor = state.sidebarFocused ? kCyan : kSlateMuted;

    Elements rows;
    rows.push_back(hbox({
        text("◈ EXPLORER") | bold | color(headerColor),
        filler(),
        text(state.sidebarFocused ? "ACTIVE" : "Tab") | color(state.sidebarFocused ? kCyan : kSlateDim),
    }));
    rows.push_back(separatorStyled(LIGHT) | color(kBorderInactive));

    if (!state.workspaceDirLabel.empty()) {
        rows.push_back(text("Dir: " + truncateMiddle(state.workspaceDirLabel, 24)) | color(kSlateMuted));
    }
    if (!state.databasePathLabel.empty()) {
        rows.push_back(text("DB:  " + truncateMiddle(state.databasePathLabel, 24)) | color(kSlateDim));
    }
    rows.push_back(separatorStyled(LIGHT) | color(kBorderInactive));

    if (state.explorerItems.empty()) {
        rows.push_back(text("No files or notes yet.") | color(kSlateDim));
        rows.push_back(text("Press [n] or :new") | color(kCyan));
    } else {
        const int total = static_cast<int>(state.explorerItems.size());
        const int selected = std::clamp(state.explorerSelected, 0, total - 1);
        const int maxVisible = 18;
        const int start = std::max(0, std::min(selected - maxVisible / 2, total - maxVisible));
        const int end = std::min(total, start + maxVisible);

        std::optional<ExplorerKind> lastKind;
        for (int i = start; i < end; ++i) {
            const auto& item = state.explorerItems[static_cast<std::size_t>(i)];
            if (!lastKind.has_value() || *lastKind != item.kind) {
                lastKind = item.kind;
                const std::string sec = (item.kind == ExplorerKind::File)
                                            ? "▾ WORKSPACE FILES"
                                            : "▾ SQLITE NOTES";
                rows.push_back(text(sec) | bold | color(kViolet));
            }

            const bool isSel = (i == selected);
            const std::string prefix = item.active ? "● " : (isSel ? "▸ " : "  ");
            std::string label = prefix + item.label;
            if (label.size() > 28) {
                label = label.substr(0, 25) + "...";
            }

            Element row = text(label);
            if (isSel && state.sidebarFocused) {
                row = row | bold | color(Color::Black) | bgcolor(kCyan);
            } else if (item.active) {
                row = row | bold | color(kEmerald);
            } else if (isSel) {
                row = row | color(kCyan);
            } else {
                row = row | color(Color::White);
            }
            rows.push_back(std::move(row));
        }
    }

    rows.push_back(filler());
    rows.push_back(separatorStyled(LIGHT) | color(kBorderInactive));
    rows.push_back(text("[n] New  [Enter] Open") | color(kSlateDim));
    rows.push_back(text("[d] Del  [Ctrl+B] Hide") | color(kSlateDim));

    return vbox(std::move(rows)) |
           size(WIDTH, EQUAL, 31) |
           borderStyled(ROUNDED, borderColor);
}

Element renderAiDrawer(const WorkspaceViewState& state) {
    Elements rows;
    rows.push_back(hbox({
        text("◈ REX AI & VOICE ") | bold | color(kViolet),
        text("[" + state.aiProviderLabel + "]") | color(kCyan),
        text("  Voice: " + state.voiceStatusLabel) | color(state.voiceActive ? kEmerald : kSlateMuted),
        filler(),
        text("[Enter: Ask | :voice speak | Esc: Close]") | color(kSlateDim),
    }));

    if (state.aiInputElement) {
        rows.push_back(hbox({
            text("❯ ") | bold | color(kCyan),
            state.aiInputElement | flex,
        }));
    } else if (!state.aiQuestion.empty()) {
        rows.push_back(text("Q: " + state.aiQuestion) | color(kAmber));
    }

    rows.push_back(separatorStyled(LIGHT) | color(kBorderInactive));

    if (state.aiBusy) {
        rows.push_back(text("✦ Rex is analyzing your notes...") | color(kViolet));
    } else if (!state.aiAnswer.empty()) {
        rows.push_back(paragraph(state.aiAnswer) | color(Color::White));
        if (!state.aiCitedNotes.empty()) {
            std::string cited = "Sources: ";
            for (std::size_t i = 0; i < state.aiCitedNotes.size(); ++i) {
                if (i > 0) cited += ", ";
                cited += state.aiCitedNotes[i];
            }
            rows.push_back(text(cited) | color(kSlateMuted));
        }
    } else {
        rows.push_back(
            text("Ask about your notes, or run :voice speak / :voice auto / :voice listen.") |
            color(kSlateMuted));
    }

    return vbox(std::move(rows)) |
           borderStyled(ROUNDED, kViolet) |
           size(HEIGHT, LESS_THAN, 12);
}

Element renderListDrawer(const WorkspaceViewState& state) {
    Elements rows;
    rows.push_back(hbox({
        text("◈ " + (state.drawerTitle.empty() ? "Notes" : state.drawerTitle)) | bold | color(kCyan),
        filler(),
        text("[j/k: Select | Enter: Open | Esc: Close]") | color(kSlateDim),
    }));
    rows.push_back(separatorStyled(LIGHT) | color(kBorderInactive));

    if (state.drawerItems.empty()) {
        rows.push_back(text("No matching notes found.") | color(kSlateDim));
    } else {
        const int total = static_cast<int>(state.drawerItems.size());
        const int selected = std::clamp(state.drawerSelected, 0, total - 1);
        const int maxVisible = 6;
        const int start = std::max(0, std::min(selected - maxVisible / 2, total - maxVisible));
        const int end = std::min(total, start + maxVisible);

        for (int i = start; i < end; ++i) {
            const auto& item = state.drawerItems[static_cast<std::size_t>(i)];
            const bool isSel = (i == selected);
            std::string line = (isSel ? "▸ " : "  ") +
                               ("#" + std::to_string(item.id) + " ") +
                               item.title;
            if (!item.detail.empty()) {
                line += " — " + item.detail;
            }
            Element el = text(line);
            if (isSel) {
                el = el | bold | color(Color::Black) | bgcolor(kCyan);
            } else {
                el = el | color(Color::White);
            }
            rows.push_back(std::move(el));
        }
    }

    return vbox(std::move(rows)) |
           borderStyled(ROUNDED, kCyan) |
           size(HEIGHT, LESS_THAN, 11);
}

Element renderHelpDrawer() {
    Elements rows{
        text("◈ COMMANDS & SHORTCUTS") | bold | color(kCyan),
        separatorStyled(LIGHT) | color(kBorderInactive),
        text("Explorer:   Tab (focus sidebar), Ctrl+B / :files (toggle), n (new note), d (delete), Enter (open)") | color(kSlateMuted),
        text("Vim Edit:   h/j/k/l, 0/$, gg/G, :12 (goto line), i/a/A/o (insert), x (delete char), Esc") | color(kSlateMuted),
        text("Files & DB: :w [path], :q, :wq, :q!, :new [title], :notes, :search <q> (/), :import, :export") | color(kSlateMuted),
        text("AI & Voice: :ai [question], :voice [speak|auto|listen|off|on], :rex [pet|pause|roam|hide|show]") | color(kSlateMuted),
    };
    return vbox(std::move(rows)) | borderStyled(ROUNDED, kCyan);
}

Element renderStatusBar(const WorkspaceViewState& state) {
    if (state.commandText.has_value()) {
        return hbox({
            text(" COMMAND ") | bold | color(Color::Black) | bgcolor(kAmber),
            text(" :" + state.commandText.value()) | bold | color(kAmber),
            filler(),
            text("[Enter: Run | Esc: Cancel]") | color(kSlateDim),
        });
    }

    const Color modeBg = state.insertMode ? kEmerald : (state.sidebarFocused ? kViolet : kCyan);
    const std::string modeText = state.insertMode
                                     ? " INSERT "
                                     : (state.sidebarFocused ? " EXPLORER " : " NORMAL ");

    return hbox({
        text(modeText) | bold | color(Color::Black) | bgcolor(modeBg),
        text(" " + state.statusMessage) | color(Color::White),
        filler(),
        text("AI:" + state.aiProviderLabel) | color(state.aiProviderLabel == "off" ? kSlateDim : kViolet),
        text(" │ ") | color(kBorderInactive),
        text("VOICE:" + state.voiceStatusLabel) | color(state.voiceActive ? kEmerald : kSlateMuted),
        text(" │ ") | color(kBorderInactive),
        text("Tab:Files  :ai  :voice  :help") | color(kSlateDim),
    });
}

}  // namespace

// Creates a Line
Element createLine(const std::string& content) {
    return text(content);
}

Element showStatusRow(
    bool insertMode,
    const std::optional<std::string>& commandText,
    const std::string& statusMessage) {
    if (commandText.has_value()) {
        return createLine(":" + commandText.value());
    }

    std::string row = insertMode ? "INSERT" : "NORMAL";
    if (!statusMessage.empty()) {
        row += " - " + statusMessage;
    }
    return createLine(row);
}

Element showTitleRow(std::string title, bool modified) {
    if (title.empty()) {
        title = "Untitled";
    }
    if (modified) {
        title += " [+]";
    }
    return createLine("Termi-Rex - " + title);
}

Element renderEditorView(
    Element body,
    bool insertMode,
    std::string title,
    const std::optional<std::string>& commandText,
    bool modified,
    const std::string& statusMessage) {
    return vbox({
        showTitleRow(title, modified),
        body | border | flex,
        showStatusRow(insertMode, commandText, statusMessage),
    });
}

Element renderWorkspaceView(Element body, const WorkspaceViewState& state) {
    Elements layout;

    if (state.mascotHeader) {
        layout.push_back(state.mascotHeader);
    }

    const Color editorBorder =
        (!state.sidebarFocused && state.drawer != ActiveDrawer::Ai) ? kCyan : kBorderInactive;

    const std::string meta = "Ln " + std::to_string(state.line) +
                             ", Col " + std::to_string(state.column) +
                             " │ DB:" + std::to_string(state.noteCount);

    Element editorHeader = hbox({
        showTitleRow(state.title, state.modified) | bold | color(state.modified ? kAmber : kCyan),
        filler(),
        text(meta) | color(kSlateMuted),
    });

    Element editorPane = vbox({
        std::move(editorHeader),
        separatorStyled(LIGHT) | color(kBorderInactive),
        std::move(body) | flex,
    }) | borderStyled(ROUNDED, editorBorder) | flex;

    if (state.showSidebar) {
        layout.push_back(hbox({
            renderSidebar(state),
            std::move(editorPane),
        }) | flex);
    } else {
        layout.push_back(std::move(editorPane) | flex);
    }

    switch (state.drawer) {
        case ActiveDrawer::Ai:
            layout.push_back(renderAiDrawer(state));
            break;
        case ActiveDrawer::Notes:
        case ActiveDrawer::Search:
            layout.push_back(renderListDrawer(state));
            break;
        case ActiveDrawer::Help:
            layout.push_back(renderHelpDrawer());
            break;
        case ActiveDrawer::None:
            break;
    }

    layout.push_back(renderStatusBar(state));
    return vbox(std::move(layout));
}
