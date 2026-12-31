#pragma once

#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/json.hpp"

namespace termi_rex::core {

struct AiConfig {
    bool enabled = false;
    std::string provider = "none";  // none, openai, anthropic, gemini, ollama, command, plugin
    std::string endpoint;
    std::string apiKey;
    std::string apiKeyEnv;
    std::string model;
    std::string command;
    std::string pluginPath;
    std::string systemPrompt =
        "You are Rex, a concise terminal assistant inside Termi-Rex. "
        "Answer questions grounded in the user's notes and cite note titles or IDs when relevant.";
    int maxContextNotes = 5;
    double temperature = 0.2;
    int timeoutMs = 30000;
    std::map<std::string, std::string> headers;

    [[nodiscard]] std::string resolveApiKey() const;
};

struct MascotConfig {
    bool enabled = true;
    std::string name = "Rex";
    std::string style = "dino";  // dino, compact
    int roamIntervalMs = 120;
    std::vector<std::string> idlePhrases{
        "Ready when you are.",
        "Use :ai or :voice to ask about notes.",
        "Press Tab to browse files & notes.",
    };
};

struct VoiceConfig {
    bool enabled = true;
    bool autoSpeak = false;
    std::string ttsCommand;  // Defaults to OS TTS (e.g. `say {text}` on macOS)
    std::string sttCommand;  // Optional speech-to-text command returning text on stdout
    int timeoutMs = 20000;
};

struct AppConfig {
    std::string databasePath;
    bool showSidebar = true;
    AiConfig ai;
    MascotConfig mascot;
    VoiceConfig voice;
    std::map<std::string, std::string> commandAliases;

    static AppConfig defaults();
    static std::filesystem::path defaultConfigPath();
    static std::filesystem::path defaultDatabasePath();

    static std::expected<AppConfig, std::string> fromJson(const JsonValue& json);
    static std::expected<AppConfig, std::string> loadFromFile(const std::filesystem::path& path);
    static AppConfig loadDefaultOrFallback(const std::filesystem::path& explicitPath = {});

    [[nodiscard]] JsonValue toJson() const;
    bool saveToFile(const std::filesystem::path& path, std::string* error = nullptr) const;
};

}  // namespace termi_rex::core
