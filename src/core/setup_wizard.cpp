#include "core/setup_wizard.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <system_error>

#if !defined(_WIN32)
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace termi_rex::core {

namespace {

std::string trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
        s.erase(s.begin());
    }
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    return s;
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string colorize(std::string_view text, std::string_view code, bool useColor) {
    if (!useColor) return std::string(text);
    return std::string("\033[") + std::string(code) + "m" + std::string(text) + "\033[0m";
}

std::string runQuickCommand(const char* cmd) {
#if defined(_WIN32)
    FILE* pipe = _popen(cmd, "r");
#else
    FILE* pipe = popen(cmd, "r");
#endif
    if (!pipe) return {};
    std::string out;
    std::array<char, 512> buf{};
    while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
        out += buf.data();
    }
#if defined(_WIN32)
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return out;
}

bool commandExists(const char* name) {
#if defined(_WIN32)
    const std::string cmd = std::string("where ") + name + " >NUL 2>&1";
    return std::system(cmd.c_str()) == 0;
#else
    const std::string cmd = std::string("command -v ") + name + " >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
#endif
}

std::string promptLine(
    std::istream& in,
    std::ostream& out,
    const std::string& label,
    const std::string& defaultVal,
    bool useColor) {
    out << colorize("  › ", "1;36", useColor)
        << colorize(label, "1;37", useColor);
    if (!defaultVal.empty()) {
        out << colorize(" [" + defaultVal + "]", "0;33", useColor);
    }
    out << colorize(": ", "1;36", useColor) << std::flush;

    std::string line;
    if (!std::getline(in, line)) {
        return defaultVal;
    }
    line = trim(line);
    return line.empty() ? defaultVal : line;
}

bool promptYesNo(
    std::istream& in,
    std::ostream& out,
    const std::string& label,
    bool defaultVal,
    bool useColor) {
    const std::string defStr = defaultVal ? "Y/n" : "y/N";
    const std::string ans = toLower(promptLine(in, out, label, defStr, useColor));
    if (ans == defStr || ans.empty()) return defaultVal;
    if (ans == "y" || ans == "yes" || ans == "true" || ans == "1") return true;
    if (ans == "n" || ans == "no" || ans == "false" || ans == "0") return false;
    return defaultVal;
}

}  // namespace

std::vector<std::string> parseOllamaListOutput(std::string_view output) {
    std::vector<std::string> models;
    std::istringstream iss{std::string(output)};
    std::string line;
    bool firstLine = true;
    while (std::getline(iss, line)) {
        line = trim(line);
        if (line.empty()) continue;
        if (firstLine) {
            firstLine = false;
            if (line.starts_with("NAME")) continue;
        }
        std::istringstream row(line);
        std::string name;
        if (row >> name && !name.empty()) {
            models.push_back(std::move(name));
        }
    }
    return models;
}

DetectedLocalAi detectLocalAi() {
    DetectedLocalAi info;
    if (commandExists("ollama")) {
        info.hasOllama = true;
        info.ollamaModels = parseOllamaListOutput(runQuickCommand("ollama list 2>/dev/null"));
    }
    for (const char* tool : {"llama-cli", "mlx_lm.generate"}) {
        if (commandExists(tool)) {
            info.localCliTool = tool;
            break;
        }
    }
    return info;
}

bool shouldRunFirstTimeSetup(const fs::path& explicitConfigPath) {
#if !defined(_WIN32)
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        return false;
    }
#endif
    std::error_code ec;
    if (!explicitConfigPath.empty()) {
        return !fs::exists(explicitConfigPath, ec);
    }
    const fs::path localPath = fs::current_path(ec) / "termi-rex.json";
    if (!ec && fs::exists(localPath, ec)) {
        return false;
    }
    return !fs::exists(AppConfig::defaultConfigPath(), ec);
}

AppConfig runSetupWizard(
    const AppConfig& baseConfig,
    const fs::path& savePath,
    std::istream& in,
    std::ostream& out,
    bool useColor,
    const DetectedLocalAi* predetected) {
    AppConfig cfg = baseConfig;
    const DetectedLocalAi localAi = predetected ? *predetected : detectLocalAi();

    out << '\n'
        << colorize("╭────────────────────────────────────────────────────╮\n", "36", useColor)
        << colorize("│  ", "36", useColor)
        << colorize("◈ TERMI-REX ", "1;32", useColor)
        << colorize("QUICK SETUP (takes 30 seconds)        ", "1;37", useColor)
        << colorize("│\n", "36", useColor)
        << colorize("│  ", "36", useColor)
        << colorize("Press Enter anytime to keep the suggested choice. ", "0;90", useColor)
        << colorize("│\n", "36", useColor)
        << colorize("╰────────────────────────────────────────────────────╯\n", "36", useColor)
        << '\n';

    // 1. Storage location
    out << colorize("[1/4] Where should we save your notes?\n", "1;35", useColor);
    std::string dbInput = promptLine(
        in, out, "Folder or file for your notes", cfg.databasePath, useColor);
    if (!dbInput.empty()) {
        fs::path p(dbInput);
        if (p.extension() != ".db" && p.extension() != ".sqlite") {
            p /= "notes.db";
        }
        cfg.databasePath = p.string();
    }
    cfg.showSidebar = promptYesNo(
        in, out, "Show the file list on the left side?", cfg.showSidebar, useColor);

    // 2. AI helper (plain-English + auto-detection)
    out << '\n' << colorize("[2/4] Do you want an AI helper for your notes? (Optional)\n", "1;35", useColor);
    out << colorize("  1) No AI — keep everything simple & offline\n", "0;36", useColor);
    if (localAi.hasOllama && !localAi.ollamaModels.empty()) {
        out << colorize("  2) AI on my computer (Found Ollama with " +
                            std::to_string(localAi.ollamaModels.size()) + " model(s)!)\n",
                        "1;32", useColor);
    } else if (localAi.hasOllama) {
        out << colorize("  2) AI on my computer (Ollama found — free & private)\n", "0;36", useColor);
    } else {
        out << colorize("  2) AI on my computer (Ollama — free & private)\n", "0;36", useColor);
    }
    out << colorize("  3) OpenAI (needs an OpenAI account key)\n", "0;36", useColor);
    out << colorize("  4) Claude / Anthropic (needs an Anthropic key)\n", "0;36", useColor);
    out << colorize("  5) Google Gemini (needs a Gemini key)\n", "0;36", useColor);
    if (!localAi.localCliTool.empty()) {
        out << colorize("  6) Local tool found (" + localAi.localCliTool + ")\n", "1;32", useColor);
    } else {
        out << colorize("  6) Custom local AI command (advanced)\n", "0;36", useColor);
    }

    const std::string defaultAi =
        (localAi.hasOllama && !localAi.ollamaModels.empty()) ? "2" : "1";
    const std::string aiChoice = toLower(promptLine(in, out, "Pick an option", defaultAi, useColor));

    if (aiChoice == "2" || aiChoice == "ollama") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "ollama";
        cfg.ai.endpoint = "http://localhost:11434/api/chat";
        cfg.ai.apiKey.clear();
        cfg.ai.apiKeyEnv.clear();
        if (!localAi.ollamaModels.empty()) {
            out << colorize("  Found these AI models already on your computer:\n", "0;32", useColor);
            for (std::size_t i = 0; i < localAi.ollamaModels.size(); ++i) {
                out << colorize("    " + std::to_string(i + 1) + ") " + localAi.ollamaModels[i] + "\n",
                                "0;37", useColor);
            }
            const std::string pick = promptLine(in, out, "Pick a model number or type a name", "1", useColor);
            bool pickedIndex = false;
            if (!pick.empty() && std::all_of(pick.begin(), pick.end(), [](unsigned char c) { return std::isdigit(c); })) {
                const std::size_t idx = static_cast<std::size_t>(std::stoul(pick));
                if (idx >= 1 && idx <= localAi.ollamaModels.size()) {
                    cfg.ai.model = localAi.ollamaModels[idx - 1];
                    pickedIndex = true;
                }
            }
            if (!pickedIndex) {
                cfg.ai.model = pick;
            }
        } else {
            out << colorize("  Tip: No models found yet. You can download one later with:\n", "0;33", useColor);
            out << colorize("       ollama pull llama3.2\n", "0;90", useColor);
            cfg.ai.model = promptLine(
                in, out, "Which model name do you want to use?",
                cfg.ai.model.empty() ? "llama3.2" : cfg.ai.model,
                useColor);
        }
    } else if (aiChoice == "3" || aiChoice == "openai") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "openai";
        cfg.ai.endpoint = "https://api.openai.com/v1/chat/completions";
        cfg.ai.model = promptLine(
            in, out, "Which OpenAI model?",
            cfg.ai.model.empty() ? "gpt-4o-mini" : cfg.ai.model,
            useColor);
        cfg.ai.apiKeyEnv = "OPENAI_API_KEY";
        const std::string keyInput = promptLine(
            in, out, "Paste your OpenAI API key (leave blank to use OPENAI_API_KEY)", "", useColor);
        if (!keyInput.empty()) {
            cfg.ai.apiKey = keyInput;
        }
    } else if (aiChoice == "4" || aiChoice == "anthropic") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "anthropic";
        cfg.ai.endpoint = "https://api.anthropic.com/v1/messages";
        cfg.ai.model = promptLine(
            in, out, "Which Claude model?",
            cfg.ai.model.empty() ? "claude-3-5-sonnet-latest" : cfg.ai.model,
            useColor);
        cfg.ai.apiKeyEnv = "ANTHROPIC_API_KEY";
        const std::string keyInput = promptLine(
            in, out, "Paste your Anthropic API key (leave blank to use ANTHROPIC_API_KEY)", "", useColor);
        if (!keyInput.empty()) {
            cfg.ai.apiKey = keyInput;
        }
    } else if (aiChoice == "5" || aiChoice == "gemini") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "gemini";
        cfg.ai.endpoint.clear();
        cfg.ai.model = promptLine(
            in, out, "Which Gemini model?",
            cfg.ai.model.empty() ? "gemini-2.5-flash" : cfg.ai.model,
            useColor);
        cfg.ai.apiKeyEnv = "GEMINI_API_KEY";
        const std::string keyInput = promptLine(
            in, out, "Paste your Gemini API key (leave blank to use GEMINI_API_KEY)", "", useColor);
        if (!keyInput.empty()) {
            cfg.ai.apiKey = keyInput;
        }
    } else if (aiChoice == "6" || aiChoice == "local" || aiChoice == "command") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "local";
        cfg.ai.command = promptLine(
            in, out, "Command to run your local AI", cfg.ai.command, useColor);
    } else {
        cfg.ai.enabled = false;
        cfg.ai.provider = "none";
    }

    // 3. Voice assistant
    out << '\n' << colorize("[3/4] Voice (Read Answers Out Loud)\n", "1;35", useColor);
    cfg.voice.enabled = promptYesNo(
        in, out, "Turn on voice features?", cfg.voice.enabled, useColor);
    if (cfg.voice.enabled) {
        cfg.voice.autoSpeak = promptYesNo(
            in, out, "Read AI answers out loud automatically?", cfg.voice.autoSpeak, useColor);
    }

    // 4. Mascot
    out << '\n' << colorize("[4/4] Meet Your Dinosaur Buddy\n", "1;35", useColor);
    cfg.mascot.enabled = promptYesNo(
        in, out, "Show Rex walking around at the top?", cfg.mascot.enabled, useColor);
    if (cfg.mascot.enabled) {
        cfg.mascot.name = promptLine(in, out, "What would you like to name him?", cfg.mascot.name, useColor);
        const std::string style = toLower(promptLine(
            in, out, "Look: big 3D T-Rex (dino) or tiny icon (compact)?", cfg.mascot.style, useColor));
        if (style == "dino" || style == "compact") {
            cfg.mascot.style = style;
        }
    }

    std::string err;
    if (!savePath.empty() && cfg.saveToFile(savePath, &err)) {
        if (!cfg.ai.apiKey.empty()) {
            std::error_code permEc;
            fs::permissions(
                savePath,
                fs::perms::owner_read | fs::perms::owner_write,
                fs::perm_options::replace,
                permEc);
        }
        out << '\n'
            << colorize("✓ All set! Saved your preferences to: ", "1;32", useColor)
            << colorize(savePath.string(), "0;36", useColor) << '\n';
        if (!cfg.ai.apiKey.empty()) {
            out << colorize("  (Your API key is stored privately in that file — owner read/write only.)\n",
                            "0;90", useColor);
        }
    } else if (!err.empty()) {
        out << '\n'
            << colorize("! Could not save settings: " + err, "1;33", useColor) << '\n';
    }

    out << colorize("  Tip: run `termi-rex --setup` anytime to change these.\n\n", "0;90", useColor);
    return cfg;
}

}  // namespace termi_rex::core
