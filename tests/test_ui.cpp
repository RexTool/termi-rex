#include "test_framework.hpp"

#include <string>

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/screen.hpp>

#include "component/editor_buffer.hpp"
#include "component/mascot.hpp"
#include "dom/editor_view.hpp"

using namespace termi_rex;

namespace {

std::string renderToString(ftxui::Element el, int width = 80, int height = 16) {
    auto screen = ftxui::Screen::Create(
        ftxui::Dimension::Fixed(width),
        ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, el);
    return screen.ToString();
}

}  // namespace

TEST(editor_buffer_line_column_and_vim_motions) {
    std::string text = "alpha\nbeta\ngamma";
    EXPECT_EQ(component::lineCount(text), 3);

    EXPECT_EQ(component::offsetForLine(text, 1), 0);
    EXPECT_EQ(component::offsetForLine(text, 2), 6);
    EXPECT_EQ(component::offsetForLine(text, 3), 11);
    EXPECT_EQ(component::offsetForLine(text, 99), 11);

    auto lc = component::lineAndColumn(text, 8);  // "be[t]a"
    EXPECT_EQ(lc.first, 2);
    EXPECT_EQ(lc.second, 3);

    EXPECT_EQ(component::lineStartOffset(text, 8), 6);
    EXPECT_EQ(component::lineEndOffset(text, 8), 10);
    EXPECT_EQ(component::appendOffset(text, 6), 7);
    EXPECT_EQ(component::appendOffset(text, 10), 10);  // at '\n'

    int cursor = 6;  // 'b'
    EXPECT_TRUE(component::deleteCharAt(text, cursor));
    EXPECT_EQ(text, std::string("alpha\neta\ngamma"));
    EXPECT_EQ(cursor, 6);

    component::openLineBelow(text, cursor);
    EXPECT_EQ(text, std::string("alpha\neta\n\ngamma"));
    EXPECT_EQ(cursor, 10);
}

TEST(mascot_roaming_states_and_rendering) {
    core::MascotConfig cfg;
    cfg.enabled = true;
    cfg.name = "Rex";
    cfg.style = "dino";

    component::MascotController mascot(cfg);
    EXPECT_TRUE(mascot.isVisible());
    const int initialPos = mascot.position();

    for (int i = 0; i < 6; ++i) {
        mascot.tick(40);
    }
    EXPECT_NE(mascot.position(), initialPos);

    mascot.pet();
    EXPECT_EQ(mascot.mood(), component::MascotMood::Happy);
    EXPECT_FALSE(mascot.speech().empty());
    mascot.tick(60);
    EXPECT_TRUE(mascot.verticalOffset() > 0.0);

    mascot.roar();
    EXPECT_EQ(mascot.gesture(), component::MascotGesture::Roar);
    const std::string roarOut = renderToString(mascot.render(80), 80, 8);
    EXPECT_TRUE(roarOut.find("▄████▄") != std::string::npos);

    mascot.wave();
    EXPECT_EQ(mascot.gesture(), component::MascotGesture::Wave);
    EXPECT_FALSE(mascot.quoteOfTheDay().empty());

    // Long quote on a narrow terminal must render above Rex without colliding.
    mascot.say("Small notes compound into big ideas every single day.");
    const std::string narrowOut = renderToString(mascot.render(42), 42, 9);
    EXPECT_TRUE(narrowOut.find("Small notes") != std::string::npos);
    EXPECT_TRUE(narrowOut.find("▄████▄") != std::string::npos);

    mascot.setSpeaking(true);
    EXPECT_EQ(mascot.mood(), component::MascotMood::Speaking);
    const std::string speakingOut = renderToString(mascot.render(80), 80, 9);
    EXPECT_TRUE(speakingOut.find("Rex: speaking") != std::string::npos);
    mascot.setSpeaking(false);

    mascot.setThinking(true);
    EXPECT_EQ(mascot.mood(), component::MascotMood::Thinking);
    const std::string thinkingOut = renderToString(mascot.render(80), 80, 9);
    EXPECT_TRUE(thinkingOut.find("Rex: thinking...") != std::string::npos);

    mascot.setThinking(false);
    mascot.pause();
    mascot.tick(60);
    EXPECT_EQ(mascot.mood(), component::MascotMood::Sleeping);

    mascot.hide();
    EXPECT_FALSE(mascot.isVisible());
    mascot.show();
    EXPECT_TRUE(mascot.isVisible());
}

TEST(editor_view_renders_workspace_and_drawers) {
    WorkspaceViewState state;
    state.title = "notes.txt";
    state.modified = true;
    state.line = 12;
    state.column = 4;
    state.noteCount = 3;
    state.aiProviderLabel = "ollama";
    state.voiceStatusLabel = "ready";
    state.showSidebar = true;
    state.workspaceDirLabel = "/Users/demo/notes";
    state.databasePathLabel = "/Users/demo/.local/share/termi-rex/notes.db";
    state.explorerItems = {
        ExplorerItem{ExplorerKind::File, 0, "notes.txt", "notes.txt", "file", true},
        ExplorerItem{ExplorerKind::DbNote, 1, {}, "#1 Plan", "Ship", false},
    };
    state.tabs = {
        TabItem{1, "notes.txt", true, true},
        TabItem{2, "todo.md", false, false},
    };
    state.statusMessage = "line 12";
    state.drawer = ActiveDrawer::Ai;
    state.aiQuestion = "What is the plan?";
    state.aiAnswer = "Ship v1.0 cleanly.";
    state.aiCitedNotes = {"#1 Plan"};

    component::MascotController mascot;
    state.mascotHeader = mascot.render(100);

    const std::string rendered = renderToString(
        renderWorkspaceView(ftxui::text("Hello world"), state), 100, 30);

    EXPECT_TRUE(rendered.find("EXPLORER") != std::string::npos);
    EXPECT_TRUE(rendered.find("WORKSPACE FILES") != std::string::npos);
    EXPECT_TRUE(rendered.find("SQLITE NOTES") != std::string::npos);
    EXPECT_TRUE(rendered.find("todo.md") != std::string::npos);
    EXPECT_TRUE(rendered.find("Termi-Rex - notes.txt [+]") != std::string::npos);
    EXPECT_TRUE(rendered.find("Ln 12, Col 4") != std::string::npos);
    EXPECT_TRUE(rendered.find("Ship v1.0 cleanly.") != std::string::npos);
    EXPECT_TRUE(rendered.find("Sources: #1 Plan") != std::string::npos);
    EXPECT_TRUE(rendered.find("VOICE:ready") != std::string::npos);
}
