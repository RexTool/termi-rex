#include "core/config.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace termi_rex::core {

namespace {

fs::path homeDirectory() {
    if (const char* home = std::getenv("HOME"); home && *home) {
        return fs::path(home);
    }
    if (const char* userProfile = std::getenv("USERPROFILE"); userProfile && *userProfile) {
        return fs::path(userProfile);
    }
    return fs::current_path();
}

std::string expandUserPath(std::string raw) {
    if (raw == "~") {
        return homeDirectory().string();
    }
    if (raw.size() >= 2 && raw[0] == '~' && (raw[1] == '/' || raw[1] == '\\')) {
        return (homeDirectory() / raw.substr(2)).string();
    }
    return raw;
}

}  // namespace

std::string AiConfig::resolveApiKey() const {
    if (!apiKey.empty()) {
        return apiKey;
    }
    if (!apiKeyEnv.empty()) {
        if (const char* val = std::getenv(apiKeyEnv.c_str()); val && *val) {
            return std::string(val);
        }
    }
    return {};
}

AppConfig AppConfig::defaults() {
    AppConfig cfg;
    cfg.databasePath = defaultDatabasePath().string();
    cfg.commandAliases = {
        {"ask", "ai"},
        {"find", "search"},
        {"ls", "notes"},
        {"rm", "delete"},
        {"dino", "rex"},
    };
    return cfg;
}

fs::path AppConfig::defaultConfigPath() {
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return fs::path(xdg) / "termi-rex" / "config.json";
    }
    return homeDirectory() / ".config" / "termi-rex" / "config.json";
}

fs::path AppConfig::defaultDatabasePath() {
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) {
        return fs::path(xdg) / "termi-rex" / "notes.db";
    }
    return homeDirectory() / ".local" / "share" / "termi-rex" / "notes.db";
}

std::expected<AppConfig, std::string> AppConfig::fromJson(const JsonValue& json) {
    if (!json.isObject()) {
        return std::unexpected("configuration root must be a JSON object");
    }

    AppConfig cfg = defaults();

    if (const auto* db = json.get("database_path"); db && db->isString()) {
        const auto expanded = expandUserPath(db->asString());
        if (!expanded.empty()) {
            cfg.databasePath = expanded;
        }
    }
    cfg.showSidebar = json.getBool("show_sidebar", cfg.showSidebar);

    if (const auto* aiVal = json.get("ai"); aiVal && aiVal->isObject()) {
        cfg.ai.enabled = aiVal->getBool("enabled", cfg.ai.enabled);
        cfg.ai.provider = aiVal->getString("provider", cfg.ai.provider);
        cfg.ai.endpoint = aiVal->getString("endpoint", cfg.ai.endpoint);
        cfg.ai.apiKey = aiVal->getString("api_key", cfg.ai.apiKey);
        cfg.ai.apiKeyEnv = aiVal->getString("api_key_env", cfg.ai.apiKeyEnv);
        cfg.ai.model = aiVal->getString("model", cfg.ai.model);
        cfg.ai.command = aiVal->getString("command", cfg.ai.command);
        cfg.ai.pluginPath = expandUserPath(aiVal->getString("plugin_path", cfg.ai.pluginPath));
        cfg.ai.systemPrompt = aiVal->getString("system_prompt", cfg.ai.systemPrompt);
        cfg.ai.maxContextNotes = std::clamp(
            static_cast<int>(aiVal->getInt("max_context_notes", cfg.ai.maxContextNotes)), 1, 25);
        cfg.ai.temperature = std::clamp(aiVal->getDouble("temperature", cfg.ai.temperature), 0.0, 2.0);
        cfg.ai.timeoutMs = std::clamp(
            static_cast<int>(aiVal->getInt("timeout_ms", cfg.ai.timeoutMs)), 1000, 300000);

        if (const auto* headersVal = aiVal->get("headers"); headersVal && headersVal->isObject()) {
            if (const auto* obj = headersVal->asObject()) {
                for (const auto& [k, v] : *obj) {
                    if (v.isString()) {
                        cfg.ai.headers[k] = v.asString();
                    }
                }
            }
        }
    }

    if (const auto* mascotVal = json.get("mascot"); mascotVal && mascotVal->isObject()) {
        cfg.mascot.enabled = mascotVal->getBool("enabled", cfg.mascot.enabled);
        cfg.mascot.name = mascotVal->getString("name", cfg.mascot.name);
        cfg.mascot.style = mascotVal->getString("style", cfg.mascot.style);
        cfg.mascot.roamIntervalMs = std::clamp(
            static_cast<int>(mascotVal->getInt("roam_interval_ms", cfg.mascot.roamIntervalMs)),
            80,
            5000);
        if (const auto* phrases = mascotVal->get("idle_phrases"); phrases && phrases->isArray()) {
            std::vector<std::string> custom;
            for (const auto& item : *phrases->asArray()) {
                if (item.isString() && !item.asString().empty()) {
                    custom.push_back(item.asString());
                }
            }
            if (!custom.empty()) {
                cfg.mascot.idlePhrases = std::move(custom);
            }
        }
    }

    if (const auto* voiceVal = json.get("voice"); voiceVal && voiceVal->isObject()) {
        cfg.voice.enabled = voiceVal->getBool("enabled", cfg.voice.enabled);
        cfg.voice.autoSpeak = voiceVal->getBool("auto_speak", cfg.voice.autoSpeak);
        cfg.voice.ttsCommand = voiceVal->getString("tts_command", cfg.voice.ttsCommand);
        cfg.voice.sttCommand = voiceVal->getString("stt_command", cfg.voice.sttCommand);
        cfg.voice.timeoutMs = std::clamp(
            static_cast<int>(voiceVal->getInt("timeout_ms", cfg.voice.timeoutMs)),
            1000,
            120000);
    }

    if (const auto* aliasesVal = json.get("command_aliases"); aliasesVal && aliasesVal->isObject()) {
        if (const auto* obj = aliasesVal->asObject()) {
            for (const auto& [alias, target] : *obj) {
                if (!alias.empty() && target.isString() && !target.asString().empty()) {
                    cfg.commandAliases[alias] = target.asString();
                }
            }
        }
    }

    return cfg;
}

std::expected<AppConfig, std::string> AppConfig::loadFromFile(const fs::path& path) {
    std::ifstream input(path);
    if (!input) {
        return std::unexpected("could not open config file: " + path.string());
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    auto parsed = JsonValue::parse(buffer.str());
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    return fromJson(*parsed);
}

AppConfig AppConfig::loadDefaultOrFallback(const fs::path& explicitPath) {
    std::error_code ec;
    if (!explicitPath.empty()) {
        if (auto cfg = loadFromFile(explicitPath)) {
            return *cfg;
        }
        return defaults();
    }

    const fs::path localPath = fs::current_path(ec) / "termi-rex.json";
    if (!ec && fs::exists(localPath, ec)) {
        if (auto cfg = loadFromFile(localPath)) {
            return *cfg;
        }
    }

    const fs::path userPath = defaultConfigPath();
    if (fs::exists(userPath, ec)) {
        if (auto cfg = loadFromFile(userPath)) {
            return *cfg;
        }
    }

    return defaults();
}

JsonValue AppConfig::toJson() const {
    JsonValue::Object headersObj;
    for (const auto& [k, v] : ai.headers) {
        headersObj[k] = JsonValue(v);
    }

    JsonValue::Object aiObj{
        {"enabled", JsonValue(ai.enabled)},
        {"provider", JsonValue(ai.provider)},
        {"endpoint", JsonValue(ai.endpoint)},
        {"api_key", JsonValue(ai.apiKey)},
        {"api_key_env", JsonValue(ai.apiKeyEnv)},
        {"model", JsonValue(ai.model)},
        {"command", JsonValue(ai.command)},
        {"plugin_path", JsonValue(ai.pluginPath)},
        {"system_prompt", JsonValue(ai.systemPrompt)},
        {"max_context_notes", JsonValue(ai.maxContextNotes)},
        {"temperature", JsonValue(ai.temperature)},
        {"timeout_ms", JsonValue(ai.timeoutMs)},
        {"headers", JsonValue(std::move(headersObj))},
    };

    JsonValue::Array phrasesArr;
    for (const auto& phrase : mascot.idlePhrases) {
        phrasesArr.emplace_back(phrase);
    }

    JsonValue::Object mascotObj{
        {"enabled", JsonValue(mascot.enabled)},
        {"name", JsonValue(mascot.name)},
        {"style", JsonValue(mascot.style)},
        {"roam_interval_ms", JsonValue(mascot.roamIntervalMs)},
        {"idle_phrases", JsonValue(std::move(phrasesArr))},
    };

    JsonValue::Object voiceObj{
        {"enabled", JsonValue(voice.enabled)},
        {"auto_speak", JsonValue(voice.autoSpeak)},
        {"tts_command", JsonValue(voice.ttsCommand)},
        {"stt_command", JsonValue(voice.sttCommand)},
        {"timeout_ms", JsonValue(voice.timeoutMs)},
    };

    JsonValue::Object aliasesObj;
    for (const auto& [k, v] : commandAliases) {
        aliasesObj[k] = JsonValue(v);
    }

    return JsonValue(JsonValue::Object{
        {"database_path", JsonValue(databasePath)},
        {"show_sidebar", JsonValue(showSidebar)},
        {"ai", JsonValue(std::move(aiObj))},
        {"mascot", JsonValue(std::move(mascotObj))},
        {"voice", JsonValue(std::move(voiceObj))},
        {"command_aliases", JsonValue(std::move(aliasesObj))},
    });
}

bool AppConfig::saveToFile(const fs::path& path, std::string* error) const {
    std::error_code ec;
    if (!path.parent_path().empty()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) {
            if (error) *error = ec.message();
            return false;
        }
    }

    std::ofstream out(path);
    if (!out) {
        if (error) *error = "failed to open file for writing: " + path.string();
        return false;
    }

    out << toJson().dump(2) << '\n';
    if (!out) {
        if (error) *error = "failed to write config file: " + path.string();
        return false;
    }
    return true;
}

}  // namespace termi_rex::core
