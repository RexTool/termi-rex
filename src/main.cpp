#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/screen/terminal.hpp>

#include "ai/note_ai_service.hpp"
#include "ai/providers.hpp"
#include "ai/voice_service.hpp"
#include "component/editor_buffer.hpp"
#include "component/mascot.hpp"
#include "core/command_parser.hpp"
#include "core/config.hpp"
#include "core/setup_wizard.hpp"
#include "document/buffer_manager.hpp"
#include "document/document.hpp"
#include "document/note_store.hpp"
#include "dom/editor_view.hpp"

namespace fs = std::filesystem;

namespace {

struct CliOptions {
    std::optional<std::string> filePath;
    std::optional<std::string> dbPath;
    std::optional<std::string> configPath;
    std::optional<std::string> noteSelector;
    bool runSetup = false;
    bool showVersion = false;
    bool showHelp = false;
};

void printUsage(const char* argv0) {
    std::cout
        << "Usage: " << argv0 << " [options] [file]\n"
        << "Options:\n"
        << "  --setup           Run interactive first-time setup wizard\n"
        << "  -v, --version     Show version number\n"
        << "  --db <path>       Path to SQLite notes database\n"
        << "  --config <path>   Path to JSON configuration file\n"
        << "  --note <id|title> Open a note directly from SQLite\n"
        << "  -h, --help        Show this help message\n";
}

bool parseCli(int argc, char* argv[], CliOptions& opts, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            opts.showHelp = true;
            return true;
        }
        if (arg == "-v" || arg == "--version") {
            opts.showVersion = true;
            return true;
        }
        if (arg == "--setup") {
            opts.runSetup = true;
            continue;
        }
        if (arg == "--db" || arg == "--config" || arg == "--note") {
            if (i + 1 >= argc) {
                error = "missing value for " + arg;
                return false;
            }
            const std::string val = argv[++i];
            if (arg == "--db") opts.dbPath = val;
            else if (arg == "--config") opts.configPath = val;
            else opts.noteSelector = val;
            continue;
        }
        if (arg.starts_with('-')) {
            error = "unknown option: " + arg;
            return false;
        }
        if (opts.filePath.has_value()) {
            error = "unexpected extra positional argument: " + arg;
            return false;
        }
        opts.filePath = arg;
    }
    return true;
}

std::optional<std::int64_t> tryParseId(std::string_view text) {
    if (text.empty()) return std::nullopt;
    std::int64_t value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') return std::nullopt;
        value = value * 10 + (ch - '0');
    }
    return value > 0 ? std::optional<std::int64_t>(value) : std::nullopt;
}

}  // namespace

int main(int argc, char* argv[]) {
    CliOptions cli;
    std::string cliError;
    if (!parseCli(argc, argv, cli, cliError)) {
        std::cerr << "Error: " << cliError << '\n';
        printUsage(argv[0]);
        return 1;
    }
    if (cli.showHelp) {
        printUsage(argv[0]);
        return 0;
    }
    if (cli.showVersion) {
#ifdef TERMI_REX_VERSION
        std::cout << "termi-rex " << TERMI_REX_VERSION << '\n';
#else
        std::cout << "termi-rex dev\n";
#endif
        return 0;
    }

    const fs::path explicitCfg = cli.configPath ? fs::path(*cli.configPath) : fs::path{};
    auto config = termi_rex::core::AppConfig::loadDefaultOrFallback(explicitCfg);
    if (cli.dbPath.has_value()) {
        config.databasePath = *cli.dbPath;
    }

    if (cli.runSetup || termi_rex::core::shouldRunFirstTimeSetup(explicitCfg)) {
        const fs::path saveTarget =
            explicitCfg.empty() ? termi_rex::core::AppConfig::defaultConfigPath() : explicitCfg;
        config = termi_rex::core::runSetupWizard(config, saveTarget);
        if (cli.dbPath.has_value()) {
            config.databasePath = *cli.dbPath;
        }
    }

    termi_rex::document::NoteStore store;
    if (auto openRes = store.open(config.databasePath); !openRes) {
        std::cerr << "Warning: SQLite database unavailable (" << openRes.error() << ")\n";
    }

    std::string note;
    std::string originalNote;
    std::string activeTitle = "Untitled";
    std::optional<fs::path> activeFilePath;
    std::optional<std::int64_t> activeNoteId;

    if (cli.noteSelector.has_value() && store.isOpen()) {
        std::optional<termi_rex::document::Note> found;
        if (auto id = tryParseId(*cli.noteSelector)) {
            if (auto res = store.getNote(*id)) found = *res;
        }
        if (!found) {
            if (auto res = store.findByTitle(*cli.noteSelector)) found = *res;
        }
        if (!found) {
            std::cerr << "Note not found in database: " << *cli.noteSelector << '\n';
            return 1;
        }
        activeNoteId = found->id;
        activeTitle = found->title;
        note = found->content;
        if (!found->sourcePath.empty()) {
            activeFilePath = fs::path(found->sourcePath);
        }
        originalNote = note;
    } else {
        const fs::path filePath = cli.filePath.has_value() ? fs::path(*cli.filePath) : fs::path("note.txt");
        NoteFile noteFile(filePath);
        if (!noteFile.load(note)) {
            std::cerr << "Could not open " << filePath << " as a text file\n";
            return 1;
        }
        activeFilePath = filePath;
        activeTitle = filePath.filename().string();
        originalNote = note;
        if (store.isOpen()) {
            if (auto existing = store.findBySourcePath(filePath.string()); existing && *existing) {
                activeNoteId = (*existing)->id;
            }
        }
    }

    auto provider = termi_rex::ai::createConfiguredProvider(config.ai);
    termi_rex::ai::NoteAiService aiService(store, config.ai, std::move(provider));
    termi_rex::ai::VoiceService voiceService(config.voice);
    termi_rex::core::CommandParser commandParser(config.commandAliases);
    termi_rex::component::MascotController mascot(config.mascot);

    std::string statusMessage = "gt/gT:Tabs  Tab:Explorer  :ai  :voice  :help";
    bool insertMode = false;
    bool pendingG = false;
    int cursorPos = 0;
    std::optional<std::string> commandText;
    std::vector<std::string> commandHistory;
    int historyIndex = -1;

    termi_rex::document::BufferManager bufferManager;
    bufferManager.addBuffer(activeTitle, note, activeFilePath, activeNoteId);

    auto stashActiveBuffer = [&]() {
        if (bufferManager.empty()) return;
        auto& buf = bufferManager.active();
        buf.title = activeTitle;
        buf.content = note;
        buf.originalContent = originalNote;
        buf.filePath = activeFilePath;
        buf.noteId = activeNoteId;
        buf.cursorPos = cursorPos;
    };

    auto applyActiveBuffer = [&]() {
        if (bufferManager.empty()) return;
        const auto& buf = bufferManager.active();
        activeTitle = buf.title;
        note = buf.content;
        originalNote = buf.originalContent;
        activeFilePath = buf.filePath;
        activeNoteId = buf.noteId;
        cursorPos = std::clamp(buf.cursorPos, 0, static_cast<int>(note.size()));
    };

    WorkspaceViewState viewState;
    viewState.showSidebar = config.showSidebar;
    viewState.aiProviderLabel = aiService.isEnabled() ? aiService.providerName() : "off";
    viewState.voiceStatusLabel = voiceService.statusLabel();
    std::string aiDraftQuestion;

    std::mutex aiMutex;
    std::optional<std::expected<termi_rex::ai::AiResponse, std::string>> pendingAiResult;
    std::optional<std::expected<void, std::string>> pendingVoiceSpeakResult;
    std::optional<std::expected<std::string, std::string>> pendingVoiceListenResult;
    std::atomic<bool> mascotVisible{mascot.isVisible()};
    std::atomic<bool> mascotTickPending{false};

    auto screen = ftxui::ScreenInteractive::Fullscreen();

    ftxui::InputOption editorOpts;
    editorOpts.multiline = true;
    editorOpts.insert = &insertMode;
    editorOpts.cursor_position = &cursorPos;
    editorOpts.transform = [](ftxui::InputState state) {
        if (state.is_placeholder) {
            return state.element | ftxui::color(ftxui::Color::RGB(100, 116, 139));
        }
        return state.element | ftxui::color(ftxui::Color::White);
    };
    auto editorInput = ftxui::Input(&note, "Start typing your note...", editorOpts);

    ftxui::InputOption aiInputOpts;
    aiInputOpts.multiline = false;
    aiInputOpts.transform = [](ftxui::InputState state) {
        if (state.is_placeholder) {
            return state.element | ftxui::color(ftxui::Color::RGB(100, 116, 139));
        }
        return state.element | ftxui::color(ftxui::Color::RGB(56, 189, 248));
    };
    auto aiInput = ftxui::Input(&aiDraftQuestion, "Ask Rex about your notes...", aiInputOpts);

    auto refreshExplorer = [&]() {
        std::error_code ec;
        const fs::path cwd = fs::current_path(ec);
        viewState.workspaceDirLabel = ec ? "." : cwd.string();
        viewState.databasePathLabel = config.databasePath;
        viewState.explorerItems.clear();

        std::vector<fs::path> files;
        if (!ec) {
            for (const auto& entry : fs::directory_iterator(cwd, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                const std::string fname = entry.path().filename().string();
                if (fname.empty() || fname.front() == '.') continue;
                const std::string ext = entry.path().extension().string();
                if (ext == ".txt" || ext == ".md" || ext == ".markdown" ||
                    ext == ".note" || ext == ".json" || ext == ".log" ||
                    (activeFilePath && entry.path().filename() == activeFilePath->filename())) {
                    files.push_back(entry.path());
                }
            }
            std::sort(files.begin(), files.end());
        }

        for (const auto& fp : files) {
            const bool isCur = activeFilePath.has_value() &&
                               fp.filename() == activeFilePath->filename();
            viewState.explorerItems.push_back(ExplorerItem{
                ExplorerKind::File,
                0,
                fp,
                fp.filename().string(),
                "file",
                isCur,
            });
        }

        if (store.isOpen()) {
            if (auto notes = store.listNotes(50, 0)) {
                for (const auto& item : *notes) {
                    const bool isCur = activeNoteId.has_value() && *activeNoteId == item.id;
                    viewState.explorerItems.push_back(ExplorerItem{
                        ExplorerKind::DbNote,
                        item.id,
                        {},
                        "#" + std::to_string(item.id) + " " + item.title,
                        item.preview,
                        isCur,
                    });
                }
            }
        }

        if (viewState.explorerItems.empty()) {
            viewState.explorerSelected = 0;
        } else {
            viewState.explorerSelected = std::clamp(
                viewState.explorerSelected,
                0,
                static_cast<int>(viewState.explorerItems.size()) - 1);
        }
    };
    refreshExplorer();

    auto triggerVoiceSpeak = [&](std::string textToSpeak) {
        if (textToSpeak.empty()) {
            statusMessage = "nothing to speak";
            return;
        }
        mascot.setSpeaking(true);
        statusMessage = "speaking...";
        voiceService.speakAsync(
            std::move(textToSpeak),
            [&](std::expected<void, std::string> res) {
                {
                    std::lock_guard lock(aiMutex);
                    pendingVoiceSpeakResult = std::move(res);
                }
                screen.PostEvent(ftxui::Event::Custom);
            });
    };

    auto syncNoteToDb = [&](std::string_view title, std::string_view body, std::string_view sourcePath) {
        if (!store.isOpen()) return;
        if (activeNoteId.has_value()) {
            if (auto res = store.updateNote(*activeNoteId, title, body); !res) {
                statusMessage = "DB sync failed: " + res.error();
            }
            return;
        }
        if (!sourcePath.empty()) {
            if (auto existing = store.findBySourcePath(sourcePath); existing && *existing) {
                activeNoteId = (*existing)->id;
                (void)store.updateNote(*activeNoteId, title, body);
                return;
            }
        }
        if (auto created = store.createNote(title, body, "", sourcePath)) {
            activeNoteId = created->id;
        }
    };

    auto saveCurrentNote = [&](std::optional<fs::path> overridePath) -> bool {
        if (overridePath.has_value()) {
            NoteFile targetFile(*overridePath);
            if (!targetFile.save(note)) {
                statusMessage = "save failed: " + overridePath->string();
                return false;
            }
            activeFilePath = *overridePath;
            activeTitle = overridePath->filename().string();
            syncNoteToDb(activeTitle, note, activeFilePath->string());
            originalNote = note;
            statusMessage = "saved to " + activeFilePath->string();
            return true;
        }

        if (activeFilePath.has_value()) {
            NoteFile file(*activeFilePath);
            if (!file.save(note)) {
                statusMessage = "save failed";
                return false;
            }
            syncNoteToDb(activeTitle, note, activeFilePath->string());
            originalNote = note;
            statusMessage = "saved";
            return true;
        }

        if (store.isOpen()) {
            if (activeNoteId.has_value()) {
                if (auto res = store.updateNote(*activeNoteId, activeTitle, note); !res) {
                    statusMessage = "save failed: " + res.error();
                    return false;
                }
            } else {
                auto created = store.createNote(activeTitle, note);
                if (!created) {
                    statusMessage = "save failed: " + created.error();
                    return false;
                }
                activeNoteId = created->id;
            }
            originalNote = note;
            statusMessage = "saved note #" + std::to_string(*activeNoteId);
            return true;
        }

        statusMessage = "no file or database target";
        return false;
    };

    auto loadDbNote = [&](const termi_rex::document::Note& loaded) {
        stashActiveBuffer();
        if (bufferManager.focusByNoteId(loaded.id)) {
            applyActiveBuffer();
        } else {
            bufferManager.addBuffer(
                loaded.title,
                loaded.content,
                loaded.sourcePath.empty() ? std::nullopt : std::optional<fs::path>(loaded.sourcePath),
                loaded.id);
            applyActiveBuffer();
        }
        insertMode = false;
        viewState.drawer = ActiveDrawer::None;
        viewState.sidebarFocused = false;
        refreshExplorer();
        statusMessage = "tab #" + std::to_string(bufferManager.active().id) + ": " + loaded.title;
    };

    auto openFileBuffer = [&](const fs::path& fp) {
        stashActiveBuffer();
        if (bufferManager.focusByFilePath(fp)) {
            applyActiveBuffer();
            insertMode = false;
            viewState.drawer = ActiveDrawer::None;
            viewState.sidebarFocused = false;
            refreshExplorer();
            statusMessage = "switched to " + activeTitle;
            return;
        }
        NoteFile nf(fp);
        std::string loadedText;
        if (!nf.load(loadedText)) {
            statusMessage = "could not open " + fp.string();
            return;
        }
        std::optional<std::int64_t> dbId;
        if (store.isOpen()) {
            if (auto existing = store.findBySourcePath(fp.string()); existing && *existing) {
                dbId = (*existing)->id;
            }
        }
        bufferManager.addBuffer(fp.filename().string(), std::move(loadedText), fp, dbId);
        applyActiveBuffer();
        insertMode = false;
        viewState.drawer = ActiveDrawer::None;
        viewState.sidebarFocused = false;
        refreshExplorer();
        statusMessage = "opened tab: " + activeTitle;
    };

    auto openNotesDrawer = [&](const std::string& query, bool isSearch) {
        viewState.drawerItems.clear();
        viewState.drawerSelected = 0;
        if (!store.isOpen()) {
            statusMessage = "SQLite store is unavailable";
            return;
        }
        if (isSearch) {
            viewState.drawerTitle = "Search: \"" + query + "\"";
            if (auto res = store.searchNotes(query)) {
                for (const auto& item : *res) {
                    viewState.drawerItems.push_back(DrawerItem{item.id, item.title, item.snippet});
                }
                viewState.drawer = ActiveDrawer::Search;
                statusMessage = std::to_string(viewState.drawerItems.size()) + " match(es)";
            } else {
                statusMessage = "search error: " + res.error();
            }
        } else {
            viewState.drawerTitle = "Saved Notes";
            if (auto res = store.listNotes()) {
                for (const auto& item : *res) {
                    viewState.drawerItems.push_back(DrawerItem{item.id, item.title, item.preview});
                }
                viewState.drawer = ActiveDrawer::Notes;
                statusMessage = std::to_string(viewState.drawerItems.size()) + " note(s)";
            } else {
                statusMessage = "list error: " + res.error();
            }
        }
    };

    auto triggerAiQuestion = [&](std::string question) {
        if (question.empty()) {
            viewState.drawer = ActiveDrawer::Ai;
            viewState.aiInputFocused = true;
            aiInput->TakeFocus();
            statusMessage = "Ask Rex a question (Enter to send, Esc to close)";
            return;
        }
        if (aiService.isBusy()) {
            statusMessage = "AI request already running";
            return;
        }

        viewState.drawer = ActiveDrawer::Ai;
        viewState.aiQuestion = question;
        viewState.aiBusy = true;
        viewState.aiCitedNotes.clear();
        viewState.aiInputFocused = false;
        editorInput->TakeFocus();
        mascot.setThinking(true);
        statusMessage = "asking AI...";

        termi_rex::ai::AiNoteContext activeCtx{
            activeNoteId.value_or(0),
            activeTitle,
            note,
        };

        aiService.askAsync(
            std::move(question),
            std::move(activeCtx),
            [&](std::expected<termi_rex::ai::AiResponse, std::string> result) {
                {
                    std::lock_guard lock(aiMutex);
                    pendingAiResult = std::move(result);
                }
                screen.PostEvent(ftxui::Event::Custom);
            });
    };

    auto executeCommand = [&](const std::string& rawCmd) {
        if (!rawCmd.empty() && (commandHistory.empty() || commandHistory.back() != rawCmd)) {
            commandHistory.push_back(rawCmd);
        }
        historyIndex = -1;

        const auto cmd = commandParser.parse(rawCmd);
        switch (cmd.action) {
            case termi_rex::core::CommandAction::Empty:
                break;

            case termi_rex::core::CommandAction::Write: {
                std::optional<fs::path> pathArg;
                if (!cmd.tokens.empty()) pathArg = fs::path(cmd.tokens[0]);
                if (saveCurrentNote(pathArg)) {
                    refreshExplorer();
                    mascot.reactToCommand(cmd.action);
                }
                break;
            }

            case termi_rex::core::CommandAction::WriteQuit: {
                std::optional<fs::path> pathArg;
                if (!cmd.tokens.empty()) pathArg = fs::path(cmd.tokens[0]);
                if (saveCurrentNote(pathArg)) {
                    screen.Exit();
                }
                break;
            }

            case termi_rex::core::CommandAction::Quit:
                stashActiveBuffer();
                if (!bufferManager.hasUnsavedBuffers()) {
                    screen.Exit();
                } else {
                    statusMessage = "unsaved changes - use :w / :wq or :q! to discard";
                }
                break;

            case termi_rex::core::CommandAction::ForceQuit:
                statusMessage = "quit without saving";
                screen.Exit();
                break;

            case termi_rex::core::CommandAction::GotoLine:
                if (cmd.lineNumber.has_value()) {
                    cursorPos = termi_rex::component::offsetForLine(note, *cmd.lineNumber);
                    const auto [ln, col] = termi_rex::component::lineAndColumn(note, cursorPos);
                    statusMessage = "line " + std::to_string(ln);
                    mascot.reactToCommand(cmd.action, std::to_string(ln));
                }
                break;

            case termi_rex::core::CommandAction::NewNote: {
                stashActiveBuffer();
                const std::string title = cmd.argument.empty() ? "Untitled Note" : cmd.argument;
                if (store.isOpen()) {
                    if (auto created = store.createNote(title, "")) {
                        loadDbNote(*created);
                        statusMessage = "new tab #" + std::to_string(created->id) + ": " + title;
                    } else {
                        statusMessage = "new failed: " + created.error();
                    }
                } else {
                    bufferManager.addBuffer(title, "");
                    applyActiveBuffer();
                    refreshExplorer();
                    statusMessage = "new tab: " + title;
                }
                break;
            }

            case termi_rex::core::CommandAction::OpenNote: {
                if (cmd.argument.empty()) {
                    openNotesDrawer("", false);
                    break;
                }
                // Check if argument is an existing file path or has a file extension.
                std::error_code ec;
                const fs::path maybePath(cmd.argument);
                if (fs::exists(maybePath, ec) || maybePath.has_extension() ||
                    cmd.argument.find('/') != std::string::npos) {
                    openFileBuffer(maybePath);
                    break;
                }
                if (!store.isOpen()) {
                    openFileBuffer(maybePath);
                    break;
                }
                std::optional<termi_rex::document::Note> found;
                if (auto id = tryParseId(cmd.argument)) {
                    if (auto res = store.getNote(*id)) found = *res;
                }
                if (!found) {
                    if (auto res = store.findByTitle(cmd.argument)) found = *res;
                }
                if (found) {
                    loadDbNote(*found);
                } else {
                    statusMessage = "not found: " + cmd.argument;
                }
                break;
            }

            case termi_rex::core::CommandAction::ListNotes:
                openNotesDrawer("", false);
                break;

            case termi_rex::core::CommandAction::DeleteNote: {
                if (!store.isOpen()) {
                    statusMessage = "SQLite store is unavailable";
                    break;
                }
                std::optional<std::int64_t> targetId = activeNoteId;
                if (!cmd.argument.empty()) {
                    targetId = tryParseId(cmd.argument);
                    if (!targetId) {
                        if (auto res = store.findByTitle(cmd.argument); res && *res) {
                            targetId = (*res)->id;
                        }
                    }
                }
                if (!targetId) {
                    statusMessage = "specify note id/title to delete";
                    break;
                }
                if (auto del = store.deleteNote(*targetId); del && *del) {
                    if (activeNoteId == targetId) {
                        activeNoteId.reset();
                    }
                    refreshExplorer();
                    statusMessage = "deleted note #" + std::to_string(*targetId);
                } else {
                    statusMessage = "could not delete note";
                }
                break;
            }

            case termi_rex::core::CommandAction::SearchNotes:
                if (cmd.argument.empty()) {
                    openNotesDrawer("", false);
                } else {
                    mascot.reactToCommand(cmd.action);
                    openNotesDrawer(cmd.argument, true);
                }
                break;

            case termi_rex::core::CommandAction::ImportFile: {
                if (cmd.tokens.empty()) {
                    statusMessage = "usage: :import <file> [title]";
                    break;
                }
                if (!store.isOpen()) {
                    statusMessage = "SQLite store is unavailable";
                    break;
                }
                const fs::path src(cmd.tokens[0]);
                const std::string title = cmd.tokens.size() >= 2 ? cmd.tokens[1] : "";
                if (auto imported = store.importTextFile(src, title)) {
                    mascot.reactToCommand(cmd.action, "Imported #" + std::to_string(imported->id));
                    if (note == originalNote) {
                        loadDbNote(*imported);
                        statusMessage = "imported #" + std::to_string(imported->id) + " from " + src.string();
                    } else {
                        statusMessage = "imported #" + std::to_string(imported->id) + " (use :open " +
                                        std::to_string(imported->id) + ")";
                    }
                } else {
                    statusMessage = "import failed: " + imported.error();
                }
                break;
            }

            case termi_rex::core::CommandAction::ExportFile: {
                if (cmd.tokens.empty()) {
                    statusMessage = "usage: :export <file>";
                    break;
                }
                const fs::path dst(cmd.tokens[0]);
                NoteFile out(dst);
                if (out.save(note)) {
                    mascot.reactToCommand(cmd.action, "Exported!");
                    statusMessage = "exported to " + dst.string();
                } else {
                    statusMessage = "export failed: " + dst.string();
                }
                break;
            }

            case termi_rex::core::CommandAction::AskAi:
                triggerAiQuestion(cmd.argument);
                break;

            case termi_rex::core::CommandAction::Voice: {
                const std::string sub = cmd.tokens.empty() ? "speak" : cmd.tokens[0];
                if (sub == "off") {
                    voiceService.stop();
                    voiceService.setEnabled(false);
                    mascot.setSpeaking(false);
                    statusMessage = "voice disabled";
                } else if (sub == "on") {
                    voiceService.setEnabled(true);
                    statusMessage = "voice enabled";
                } else if (sub == "stop") {
                    voiceService.stop();
                    mascot.setSpeaking(false);
                    statusMessage = "voice stopped";
                } else if (sub == "auto") {
                    voiceService.setEnabled(true);
                    voiceService.setAutoSpeak(!voiceService.autoSpeak());
                    statusMessage = voiceService.autoSpeak() ? "voice auto-speak ON" : "voice auto-speak OFF";
                } else if (sub == "listen") {
                    statusMessage = "listening for voice input...";
                    mascot.say("Listening...", 20);
                    voiceService.listenAsync([&](std::expected<std::string, std::string> res) {
                        {
                            std::lock_guard lock(aiMutex);
                            pendingVoiceListenResult = std::move(res);
                        }
                        screen.PostEvent(ftxui::Event::Custom);
                    });
                } else if (sub == "speak") {
                    std::string toSpeak = cmd.tokens.size() > 1
                                              ? cmd.argument.substr(cmd.argument.find("speak") + 5)
                                              : (!viewState.aiAnswer.empty() ? viewState.aiAnswer : note);
                    triggerVoiceSpeak(std::move(toSpeak));
                } else {
                    triggerVoiceSpeak(cmd.argument);
                }
                break;
            }

            case termi_rex::core::CommandAction::Sidebar: {
                const std::string sub = cmd.tokens.empty() ? "toggle" : cmd.tokens[0];
                if (sub == "show" || sub == "on") {
                    viewState.showSidebar = true;
                } else if (sub == "hide" || sub == "off") {
                    viewState.showSidebar = false;
                    viewState.sidebarFocused = false;
                } else if (sub == "focus") {
                    viewState.showSidebar = true;
                    viewState.sidebarFocused = true;
                } else {
                    viewState.showSidebar = !viewState.showSidebar;
                    if (!viewState.showSidebar) viewState.sidebarFocused = false;
                }
                refreshExplorer();
                statusMessage = viewState.showSidebar ? "explorer visible" : "explorer hidden";
                break;
            }

            case termi_rex::core::CommandAction::BufferNext:
                stashActiveBuffer();
                bufferManager.next();
                applyActiveBuffer();
                refreshExplorer();
                statusMessage = "tab: " + activeTitle;
                break;

            case termi_rex::core::CommandAction::BufferPrev:
                stashActiveBuffer();
                bufferManager.prev();
                applyActiveBuffer();
                refreshExplorer();
                statusMessage = "tab: " + activeTitle;
                break;

            case termi_rex::core::CommandAction::BufferClose: {
                stashActiveBuffer();
                const bool force = (cmd.name == "bd!");
                if (bufferManager.size() <= 1) {
                    statusMessage = "cannot close the last tab (use :q)";
                    break;
                }
                if (!bufferManager.closeActive(force)) {
                    statusMessage = "unsaved changes - use :w or :bd! to force close";
                    break;
                }
                applyActiveBuffer();
                refreshExplorer();
                statusMessage = "closed tab (now: " + activeTitle + ")";
                break;
            }

            case termi_rex::core::CommandAction::BufferList: {
                stashActiveBuffer();
                std::string list = "Tabs: ";
                for (std::size_t i = 0; i < bufferManager.buffers().size(); ++i) {
                    const auto& b = bufferManager.buffers()[i];
                    if (i > 0) list += " | ";
                    if (i == bufferManager.activeIndex()) list += "*";
                    list += b.title + (b.isModified() ? "[+]" : "");
                }
                statusMessage = std::move(list);
                break;
            }

            case termi_rex::core::CommandAction::Setup:
                statusMessage = "Run `termi-rex --setup` in your shell to launch the setup wizard.";
                break;

            case termi_rex::core::CommandAction::Mascot: {
                const std::string sub = cmd.tokens.empty() ? "pet" : cmd.tokens[0];
                if (sub == "pet") {
                    mascot.pet();
                    statusMessage = "you pet " + mascot.name();
                } else if (sub == "roar") {
                    mascot.roar();
                    statusMessage = mascot.name() + " roars!";
                } else if (sub == "wave" || sub == "hi") {
                    mascot.wave();
                    statusMessage = mascot.name() + " waves!";
                } else if (sub == "hop" || sub == "jump") {
                    mascot.hop(1.0);
                    statusMessage = mascot.name() + " hops!";
                } else if (sub == "quote" || sub == "qotd") {
                    mascot.showQuoteOfTheDay();
                    statusMessage = "Quote of the day";
                } else if (sub == "pause" || sub == "sleep") {
                    mascot.pause();
                    statusMessage = mascot.name() + " is resting";
                } else if (sub == "roam" || sub == "wake" || sub == "resume") {
                    mascot.resume();
                    statusMessage = mascot.name() + " is roaming";
                } else if (sub == "hide" || sub == "off") {
                    mascot.hide();
                    mascotVisible.store(false);
                    statusMessage = mascot.name() + " hidden";
                } else if (sub == "show" || sub == "on") {
                    mascot.show();
                    mascotVisible.store(true);
                    statusMessage = mascot.name() + " visible";
                } else {
                    mascot.say(cmd.argument, 24);
                    statusMessage = mascot.name() + " speaks";
                }
                break;
            }

            case termi_rex::core::CommandAction::Help:
                viewState.drawer = (viewState.drawer == ActiveDrawer::Help)
                                       ? ActiveDrawer::None
                                       : ActiveDrawer::Help;
                mascot.reactToCommand(cmd.action);
                break;

            case termi_rex::core::CommandAction::Unknown:
                statusMessage = "unknown command: :" + cmd.name;
                break;
        }
    };

    auto rootContainer = ftxui::Container::Vertical({editorInput, aiInput});

    auto mainComponent = ftxui::CatchEvent(rootContainer, [&](ftxui::Event event) {
        // Apply mascot animation ticks and completed async AI responses on the UI thread.
        if (event == ftxui::Event::Custom) {
            if (mascotTickPending.exchange(false) && mascot.isVisible()) {
                mascot.tick(std::max(40, ftxui::Terminal::Size().dimx));
            }
            std::optional<std::expected<termi_rex::ai::AiResponse, std::string>> ready;
            std::optional<std::expected<void, std::string>> voiceSpeakReady;
            std::optional<std::expected<std::string, std::string>> voiceListenReady;
            {
                std::lock_guard lock(aiMutex);
                if (pendingAiResult.has_value()) {
                    ready = std::move(pendingAiResult);
                    pendingAiResult.reset();
                }
                if (pendingVoiceSpeakResult.has_value()) {
                    voiceSpeakReady = std::move(pendingVoiceSpeakResult);
                    pendingVoiceSpeakResult.reset();
                }
                if (pendingVoiceListenResult.has_value()) {
                    voiceListenReady = std::move(pendingVoiceListenResult);
                    pendingVoiceListenResult.reset();
                }
            }
            if (ready.has_value()) {
                viewState.aiBusy = false;
                mascot.setThinking(false);
                if (*ready) {
                    viewState.aiAnswer = (*ready)->answer;
                    viewState.aiCitedNotes = (*ready)->citedNotes;
                    mascot.say("Got an answer!", 22);
                    statusMessage = "AI answered via " + (*ready)->providerName;
                    if (voiceService.autoSpeak()) {
                        triggerVoiceSpeak(viewState.aiAnswer);
                    }
                } else {
                    viewState.aiAnswer = "Error: " + ready->error();
                    viewState.aiCitedNotes.clear();
                    mascot.say("AI hiccup...", 20);
                    statusMessage = "AI error";
                }
            }
            if (voiceSpeakReady.has_value()) {
                mascot.setSpeaking(false);
                if (*voiceSpeakReady) {
                    statusMessage = "finished speaking";
                } else {
                    statusMessage = "voice error: " + voiceSpeakReady->error();
                }
            }
            if (voiceListenReady.has_value()) {
                if (*voiceListenReady) {
                    statusMessage = "heard: " + **voiceListenReady;
                    triggerAiQuestion(**voiceListenReady);
                } else {
                    statusMessage = voiceListenReady->error();
                    mascot.say("Voice setup needed", 22);
                }
            }
            return true;
        }

        if (event == ftxui::Event::CtrlC) {
            return false;
        }

        // Ctrl+B toggles the left Explorer sidebar (VS Code-style).
        if (event == ftxui::Event::CtrlB) {
            viewState.showSidebar = !viewState.showSidebar;
            if (!viewState.showSidebar) viewState.sidebarFocused = false;
            refreshExplorer();
            statusMessage = viewState.showSidebar ? "explorer visible" : "explorer hidden";
            return true;
        }

        // Handle AI inline input when focused.
        if (viewState.drawer == ActiveDrawer::Ai && viewState.aiInputFocused) {
            if (event == ftxui::Event::Escape) {
                viewState.aiInputFocused = false;
                viewState.drawer = ActiveDrawer::None;
                editorInput->TakeFocus();
                return true;
            }
            if (event == ftxui::Event::Return) {
                std::string q = aiDraftQuestion;
                aiDraftQuestion.clear();
                triggerAiQuestion(std::move(q));
                return true;
            }
            return aiInput->OnEvent(event);
        }

        // Handle Vim command-line mode (`:`).
        if (commandText.has_value()) {
            if (event == ftxui::Event::Escape) {
                commandText.reset();
                historyIndex = -1;
            } else if (event == ftxui::Event::Return) {
                const std::string cmd = *commandText;
                commandText.reset();
                executeCommand(cmd);
            } else if (event == ftxui::Event::Backspace) {
                if (commandText->empty()) {
                    commandText.reset();
                    historyIndex = -1;
                } else {
                    commandText->pop_back();
                }
            } else if (event == ftxui::Event::ArrowUp) {
                if (!commandHistory.empty()) {
                    if (historyIndex < 0) historyIndex = static_cast<int>(commandHistory.size()) - 1;
                    else if (historyIndex > 0) --historyIndex;
                    commandText = commandHistory[static_cast<std::size_t>(historyIndex)];
                }
            } else if (event == ftxui::Event::ArrowDown) {
                if (historyIndex >= 0) {
                    if (historyIndex + 1 < static_cast<int>(commandHistory.size())) {
                        ++historyIndex;
                        commandText = commandHistory[static_cast<std::size_t>(historyIndex)];
                    } else {
                        historyIndex = -1;
                        commandText->clear();
                    }
                }
            } else if (event.is_character()) {
                *commandText += event.character();
            }
            return true;
        }

        // Handle Notes / Search list drawer navigation when open in Normal mode.
        if (!insertMode &&
            (viewState.drawer == ActiveDrawer::Notes || viewState.drawer == ActiveDrawer::Search)) {
            if (event == ftxui::Event::Escape || event == ftxui::Event::q) {
                viewState.drawer = ActiveDrawer::None;
                return true;
            }
            if (event == ftxui::Event::j || event == ftxui::Event::ArrowDown) {
                if (!viewState.drawerItems.empty()) {
                    viewState.drawerSelected =
                        (viewState.drawerSelected + 1) % static_cast<int>(viewState.drawerItems.size());
                }
                return true;
            }
            if (event == ftxui::Event::k || event == ftxui::Event::ArrowUp) {
                if (!viewState.drawerItems.empty()) {
                    const int n = static_cast<int>(viewState.drawerItems.size());
                    viewState.drawerSelected = (viewState.drawerSelected - 1 + n) % n;
                }
                return true;
            }
            if (event == ftxui::Event::Return && !viewState.drawerItems.empty()) {
                if (note != originalNote) {
                    statusMessage = "unsaved changes - save with :w or discard with :q!";
                    return true;
                }
                const auto& item =
                    viewState.drawerItems[static_cast<std::size_t>(viewState.drawerSelected)];
                if (auto loaded = store.getNote(item.id); loaded && *loaded) {
                    loadDbNote(**loaded);
                }
                return true;
            }
        }

        if (!insertMode && viewState.drawer != ActiveDrawer::None && event == ftxui::Event::Escape) {
            viewState.drawer = ActiveDrawer::None;
            return true;
        }

        if (event == ftxui::Event::Escape) {
            insertMode = false;
            pendingG = false;
            return true;
        }

        if (insertMode) {
            return editorInput->OnEvent(event);
        }

        // Tab toggles focus between the Explorer sidebar and the center Editor.
        if (event == ftxui::Event::Tab && viewState.showSidebar) {
            viewState.sidebarFocused = !viewState.sidebarFocused;
            if (viewState.sidebarFocused) refreshExplorer();
            statusMessage = viewState.sidebarFocused ? "explorer focused" : "editor focused";
            return true;
        }

        // Explorer sidebar navigation when focused.
        if (viewState.sidebarFocused && viewState.showSidebar) {
            if (event == ftxui::Event::Escape) {
                viewState.sidebarFocused = false;
                statusMessage = "editor focused";
                return true;
            }
            if (event == ftxui::Event::Character(':')) {
                commandText = "";
                return true;
            }
            if (event == ftxui::Event::j || event == ftxui::Event::ArrowDown) {
                if (!viewState.explorerItems.empty()) {
                    viewState.explorerSelected =
                        (viewState.explorerSelected + 1) % static_cast<int>(viewState.explorerItems.size());
                }
                return true;
            }
            if (event == ftxui::Event::k || event == ftxui::Event::ArrowUp) {
                if (!viewState.explorerItems.empty()) {
                    const int n = static_cast<int>(viewState.explorerItems.size());
                    viewState.explorerSelected = (viewState.explorerSelected - 1 + n) % n;
                }
                return true;
            }
            if (event == ftxui::Event::n) {
                commandText = "new ";
                return true;
            }
            if (event == ftxui::Event::r) {
                refreshExplorer();
                statusMessage = "refreshed explorer";
                return true;
            }
            if (event == ftxui::Event::d && !viewState.explorerItems.empty()) {
                const auto& sel =
                    viewState.explorerItems[static_cast<std::size_t>(viewState.explorerSelected)];
                if (sel.kind == ExplorerKind::DbNote && store.isOpen()) {
                    if (auto del = store.deleteNote(sel.noteId); del && *del) {
                        if (activeNoteId == sel.noteId) activeNoteId.reset();
                        refreshExplorer();
                        statusMessage = "deleted note #" + std::to_string(sel.noteId);
                    }
                } else {
                    statusMessage = "only SQLite notes can be deleted from explorer";
                }
                return true;
            }
            if (event == ftxui::Event::Return && !viewState.explorerItems.empty()) {
                const auto& sel =
                    viewState.explorerItems[static_cast<std::size_t>(viewState.explorerSelected)];
                if (sel.kind == ExplorerKind::File) {
                    openFileBuffer(sel.filePath);
                } else if (store.isOpen()) {
                    if (auto loaded = store.getNote(sel.noteId); loaded && *loaded) {
                        loadDbNote(**loaded);
                    }
                }
                return true;
            }
            return true;
        }

        // Normal mode bindings.
        if (event == ftxui::Event::Character(':')) {
            pendingG = false;
            commandText = "";
            return true;
        }
        if (event == ftxui::Event::Character('/')) {
            pendingG = false;
            commandText = "search ";
            return true;
        }

        if (event == ftxui::Event::g) {
            if (pendingG) {
                cursorPos = 0;
                pendingG = false;
            } else {
                pendingG = true;
            }
            return true;
        }
        if (pendingG && event == ftxui::Event::t) {
            pendingG = false;
            stashActiveBuffer();
            bufferManager.next();
            applyActiveBuffer();
            refreshExplorer();
            statusMessage = "tab: " + activeTitle;
            return true;
        }
        if (pendingG && event == ftxui::Event::T) {
            pendingG = false;
            stashActiveBuffer();
            bufferManager.prev();
            applyActiveBuffer();
            refreshExplorer();
            statusMessage = "tab: " + activeTitle;
            return true;
        }
        pendingG = false;

        if (event == ftxui::Event::G) {
            cursorPos = static_cast<int>(note.size());
        } else if (event == ftxui::Event::i) {
            insertMode = true;
            statusMessage.clear();
        } else if (event == ftxui::Event::a) {
            cursorPos = termi_rex::component::appendOffset(note, cursorPos);
            insertMode = true;
            statusMessage.clear();
        } else if (event == ftxui::Event::A) {
            cursorPos = termi_rex::component::lineEndOffset(note, cursorPos);
            insertMode = true;
            statusMessage.clear();
        } else if (event == ftxui::Event::o) {
            termi_rex::component::openLineBelow(note, cursorPos);
            insertMode = true;
            statusMessage.clear();
        } else if (event == ftxui::Event::x) {
            termi_rex::component::deleteCharAt(note, cursorPos);
        } else if (event == ftxui::Event::Character('0') || event == ftxui::Event::Character('^')) {
            cursorPos = termi_rex::component::lineStartOffset(note, cursorPos);
        } else if (event == ftxui::Event::Character('$')) {
            cursorPos = termi_rex::component::lineEndOffset(note, cursorPos);
        } else if (event == ftxui::Event::h || event == ftxui::Event::ArrowLeft) {
            editorInput->OnEvent(ftxui::Event::ArrowLeft);
        } else if (event == ftxui::Event::j || event == ftxui::Event::ArrowDown) {
            editorInput->OnEvent(ftxui::Event::ArrowDown);
        } else if (event == ftxui::Event::k || event == ftxui::Event::ArrowUp) {
            editorInput->OnEvent(ftxui::Event::ArrowUp);
        } else if (event == ftxui::Event::l || event == ftxui::Event::ArrowRight) {
            editorInput->OnEvent(ftxui::Event::ArrowRight);
        }
        return true;
    });

    auto view = ftxui::Renderer(mainComponent, [&] {
        const auto [line, col] = termi_rex::component::lineAndColumn(note, cursorPos);
        const int termWidth = std::max(40, ftxui::Terminal::Size().dimx);

        viewState.insertMode = insertMode;
        viewState.title = activeTitle;
        viewState.commandText = commandText;
        viewState.modified = (note != originalNote);
        viewState.statusMessage = statusMessage;
        viewState.line = line;
        viewState.column = col;
        viewState.noteCount = store.isOpen() ? store.countNotes() : 0;
        viewState.aiProviderLabel = aiService.isEnabled() ? aiService.providerName() : "off";
        viewState.voiceStatusLabel = voiceService.statusLabel();
        viewState.voiceActive = (voiceService.state() == termi_rex::ai::VoiceState::Speaking ||
                                 voiceService.state() == termi_rex::ai::VoiceState::Listening);
        viewState.tabs.clear();
        for (std::size_t i = 0; i < bufferManager.buffers().size(); ++i) {
            const auto& b = bufferManager.buffers()[i];
            const bool isActive = (i == bufferManager.activeIndex());
            viewState.tabs.push_back(TabItem{
                b.id,
                isActive ? activeTitle : b.title,
                isActive,
                isActive ? (note != originalNote) : b.isModified(),
            });
        }
        viewState.mascotHeader = mascot.isVisible() ? mascot.render(termWidth) : nullptr;
        viewState.aiInputElement = viewState.aiInputFocused ? aiInput->Render() : nullptr;

        return renderWorkspaceView(editorInput->Render(), viewState);
    });

    std::atomic<bool> keepTicking{true};
    std::thread mascotTicker([&] {
        const auto interval = std::chrono::milliseconds(config.mascot.roamIntervalMs);
        while (keepTicking.load()) {
            std::this_thread::sleep_for(interval);
            if (!keepTicking.load()) break;
            if (mascotVisible.load()) {
                mascotTickPending.store(true);
                screen.PostEvent(ftxui::Event::Custom);
            }
        }
    });

    screen.Loop(view);

    keepTicking.store(false);
    if (mascotTicker.joinable()) {
        mascotTicker.join();
    }
    return 0;
}
