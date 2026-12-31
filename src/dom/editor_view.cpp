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

Element renderAiDrawer(const WorkspaceViewState& state) {
    Elements rows;
    rows.push_back(hbox({
        text(" Ask Rex (AI: " + state.aiProviderLabel + ") ") | bold | color(Color::CyanLight),
        filler(),
        text("[Enter: Ask | Esc: Close]") | dim,
    }));

    if (state.aiInputElement) {
        rows.push_back(hbox({
            text("> ") | color(Color::YellowLight),
            state.aiInputElement | flex,
        }));
    } else if (!state.aiQuestion.empty()) {
        rows.push_back(text("Q: " + state.aiQuestion) | color(Color::YellowLight));
    }

    rows.push_back(separator());

    if (state.aiBusy) {
        rows.push_back(text("Rex is reading your notes and thinking...") | color(Color::YellowLight));
    } else if (!state.aiAnswer.empty()) {
        rows.push_back(paragraph(state.aiAnswer));
        if (!state.aiCitedNotes.empty()) {
            std::string cited = "Sources: ";
            for (std::size_t i = 0; i < state.aiCitedNotes.size(); ++i) {
                if (i > 0) cited += ", ";
                cited += state.aiCitedNotes[i];
            }
            rows.push_back(text(cited) | dim);
        }
    } else {
        rows.push_back(text("Ask a question grounded in your saved notes, e.g. \"Summarize my project tasks\".") | dim);
    }

    return window(text(" AI Assistant "), vbox(std::move(rows))) | size(HEIGHT, LESS_THAN, 14);
}

Element renderListDrawer(const WorkspaceViewState& state) {
    Elements rows;
    rows.push_back(hbox({
        text(state.drawerTitle.empty() ? "Notes" : state.drawerTitle) | bold | color(Color::CyanLight),
        filler(),
        text("[j/k: Select | Enter: Open | Esc: Close]") | dim,
    }));
    rows.push_back(separator());

    if (state.drawerItems.empty()) {
        rows.push_back(text("No matching notes found.") | dim);
    } else {
        const int total = static_cast<int>(state.drawerItems.size());
        const int selected = std::clamp(state.drawerSelected, 0, total - 1);
        const int maxVisible = 7;
        const int start = std::max(0, std::min(selected - maxVisible / 2, total - maxVisible));
        const int end = std::min(total, start + maxVisible);

        for (int i = start; i < end; ++i) {
            const auto& item = state.drawerItems[static_cast<std::size_t>(i)];
            const bool isSel = (i == selected);
            std::string line = (isSel ? "> " : "  ") +
                               ("#" + std::to_string(item.id) + " ") +
                               item.title;
            if (!item.detail.empty()) {
                line += " - " + item.detail;
            }
            Element el = text(line);
            if (isSel) {
                el = el | inverted | bold;
            }
            rows.push_back(std::move(el));
        }
    }

    return window(text(" Notes "), vbox(std::move(rows))) | size(HEIGHT, LESS_THAN, 12);
}

Element renderHelpDrawer() {
    Elements rows{
        text("Navigation: h/j/k/l, 0/$, gg/G, :12 (goto line)  |  Edit: i, a, A, o, x, Esc") | dim,
        text("Files & DB: :w [path], :q, :wq, :q!, :new [title], :notes, :open <id|title>, :delete") | dim,
        text("Search & IO: :search <query> (or /query), :import <file> [title], :export <file>") | dim,
        text("AI & Rex:   :ai [question], :rex [pet|pause|roam|hide|show]  |  Esc closes panels") | dim,
    };
    return window(text(" Termi-Rex Commands "), vbox(std::move(rows)));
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

    const std::string meta = "Ln " + std::to_string(state.line) +
                             ", Col " + std::to_string(state.column) +
                             " | DB: " + std::to_string(state.noteCount) +
                             " | AI: " + state.aiProviderLabel;
    layout.push_back(hbox({
        showTitleRow(state.title, state.modified) | bold,
        filler(),
        text(meta) | dim,
    }));

    layout.push_back(std::move(body) | border | flex);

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

    layout.push_back(showStatusRow(state.insertMode, state.commandText, state.statusMessage));
    return vbox(std::move(layout));
}
