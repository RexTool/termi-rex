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

    mascot.setThinking(true);
    EXPECT_EQ(mascot.mood(), component::MascotMood::Thinking);
    const std::string thinkingOut = renderToString(mascot.render(60), 60, 2);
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
    state.statusMessage = "line 12";
    state.drawer = ActiveDrawer::Ai;
    state.aiQuestion = "What is the plan?";
    state.aiAnswer = "Ship v1.0 cleanly.";
    state.aiCitedNotes = {"#1 Plan"};

    component::MascotController mascot;
    state.mascotHeader = mascot.render(80);

    const std::string rendered = renderToString(
        renderWorkspaceView(ftxui::text("Hello world"), state), 80, 18);

    EXPECT_TRUE(rendered.find("Termi-Rex - notes.txt [+]") != std::string::npos);
    EXPECT_TRUE(rendered.find("Ln 12, Col 4") != std::string::npos);
    EXPECT_TRUE(rendered.find("Ship v1.0 cleanly.") != std::string::npos);
    EXPECT_TRUE(rendered.find("Sources: #1 Plan") != std::string::npos);
    EXPECT_TRUE(rendered.find("NORMAL - line 12") != std::string::npos);
}
