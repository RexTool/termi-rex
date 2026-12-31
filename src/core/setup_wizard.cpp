#include "core/setup_wizard.hpp"

#include <algorithm>
#include <cctype>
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
    bool useColor) {
    AppConfig cfg = baseConfig;

    out << '\n'
        << colorize("╭──────────────────────────────────────────────────╮\n", "36", useColor)
        << colorize("│  ", "36", useColor)
        << colorize("◈ TERMI-REX ", "1;32", useColor)
        << colorize("FIRST-RUN SETUP WIZARD              ", "1;37", useColor)
        << colorize("│\n", "36", useColor)
        << colorize("│  ", "36", useColor)
        << colorize("Configure notes storage, AI, voice & Rex in 30s", "0;90", useColor)
        << colorize(" │\n", "36", useColor)
        << colorize("╰──────────────────────────────────────────────────╯\n", "36", useColor)
        << '\n';

    // 1. Storage location
    out << colorize("[1/4] Notes & Database Location\n", "1;35", useColor);
    std::string dbInput = promptLine(
        in, out, "Where should Termi-Rex save your notes.db?", cfg.databasePath, useColor);
    if (!dbInput.empty()) {
        fs::path p(dbInput);
        if (p.extension() != ".db" && p.extension() != ".sqlite") {
            p /= "notes.db";
        }
        cfg.databasePath = p.string();
    }
    cfg.showSidebar = promptYesNo(in, out, "Show Explorer sidebar on startup?", cfg.showSidebar, useColor);

    // 2. AI provider
    out << '\n' << colorize("[2/4] AI Assistant (Optional)\n", "1;35", useColor);
    out << colorize("  1) none (100% offline)   2) ollama (local)   3) openai\n", "0;36", useColor);
    out << colorize("  4) anthropic             5) gemini           6) local CLI\n", "0;36", useColor);
    const std::string aiChoice = toLower(promptLine(in, out, "Choose provider", "1", useColor));

    if (aiChoice == "2" || aiChoice == "ollama") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "ollama";
        cfg.ai.endpoint = promptLine(
            in, out, "Ollama endpoint",
            cfg.ai.endpoint.empty() ? "http://localhost:11434/api/chat" : cfg.ai.endpoint,
            useColor);
        cfg.ai.model = promptLine(
            in, out, "Model name",
            cfg.ai.model.empty() ? "llama3.2" : cfg.ai.model,
            useColor);
    } else if (aiChoice == "3" || aiChoice == "openai") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "openai";
        cfg.ai.endpoint = promptLine(
            in, out, "Endpoint URL",
            cfg.ai.endpoint.empty() ? "https://api.openai.com/v1/chat/completions" : cfg.ai.endpoint,
            useColor);
        cfg.ai.model = promptLine(
            in, out, "Model name",
            cfg.ai.model.empty() ? "gpt-4o-mini" : cfg.ai.model,
            useColor);
        cfg.ai.apiKeyEnv = promptLine(
            in, out, "API key env var",
            cfg.ai.apiKeyEnv.empty() ? "OPENAI_API_KEY" : cfg.ai.apiKeyEnv,
            useColor);
    } else if (aiChoice == "4" || aiChoice == "anthropic") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "anthropic";
        cfg.ai.model = promptLine(
            in, out, "Model name",
            cfg.ai.model.empty() ? "claude-3-5-sonnet-latest" : cfg.ai.model,
            useColor);
        cfg.ai.apiKeyEnv = promptLine(
            in, out, "API key env var",
            cfg.ai.apiKeyEnv.empty() ? "ANTHROPIC_API_KEY" : cfg.ai.apiKeyEnv,
            useColor);
    } else if (aiChoice == "5" || aiChoice == "gemini") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "gemini";
        cfg.ai.model = promptLine(
            in, out, "Model name",
            cfg.ai.model.empty() ? "gemini-2.5-flash" : cfg.ai.model,
            useColor);
        cfg.ai.apiKeyEnv = promptLine(
            in, out, "API key env var",
            cfg.ai.apiKeyEnv.empty() ? "GEMINI_API_KEY" : cfg.ai.apiKeyEnv,
            useColor);
    } else if (aiChoice == "6" || aiChoice == "local" || aiChoice == "command") {
        cfg.ai.enabled = true;
        cfg.ai.provider = "local";
        cfg.ai.command = promptLine(
            in, out, "CLI command (supports {prompt})", cfg.ai.command, useColor);
    } else {
        cfg.ai.enabled = false;
        cfg.ai.provider = "none";
    }

    // 3. Voice assistant
    out << '\n' << colorize("[3/4] Voice Assistant\n", "1;35", useColor);
    cfg.voice.enabled = promptYesNo(in, out, "Enable voice assistant (TTS/STT)?", cfg.voice.enabled, useColor);
    if (cfg.voice.enabled) {
        cfg.voice.autoSpeak = promptYesNo(
            in, out, "Auto-speak AI answers aloud?", cfg.voice.autoSpeak, useColor);
    }

    // 4. Mascot
    out << '\n' << colorize("[4/4] Meet Your T-Rex\n", "1;35", useColor);
    cfg.mascot.enabled = promptYesNo(in, out, "Show roaming Rex mascot?", cfg.mascot.enabled, useColor);
    if (cfg.mascot.enabled) {
        cfg.mascot.name = promptLine(in, out, "Mascot name", cfg.mascot.name, useColor);
        const std::string style = toLower(promptLine(
            in, out, "Mascot style (dino/compact)", cfg.mascot.style, useColor));
        if (style == "dino" || style == "compact") {
            cfg.mascot.style = style;
        }
    }

    std::string err;
    if (!savePath.empty() && cfg.saveToFile(savePath, &err)) {
        out << '\n'
            << colorize("✓ Saved configuration to: ", "1;32", useColor)
            << colorize(savePath.string(), "0;36", useColor) << '\n';
    } else if (!err.empty()) {
        out << '\n'
            << colorize("! Could not save config: " + err, "1;33", useColor) << '\n';
    }

    out << colorize("  Tip: run --setup anytime to re-configure.\n\n", "0;90", useColor);
    return cfg;
}

}  // namespace termi_rex::core
