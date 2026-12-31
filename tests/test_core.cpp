#include "test_framework.hpp"

#include <cstdlib>
#include <filesystem>

#include <sstream>

#include "core/command_parser.hpp"
#include "core/config.hpp"
#include "core/json.hpp"
#include "core/setup_wizard.hpp"

namespace fs = std::filesystem;
using namespace termi_rex::core;

TEST(json_roundtrip_and_unicode) {
    const std::string raw = R"({
        "name": "Termi-Rex \u2603",
        "count": 42,
        "ratio": 0.25,
        "active": true,
        "empty": null,
        "items": ["a", "b\nc", {"nested": false}]
    })";

    auto parsed = JsonValue::parse(raw);
    EXPECT_TRUE(parsed.has_value());
    EXPECT_TRUE(parsed->isObject());
    EXPECT_EQ(parsed->getString("name"), std::string("Termi-Rex \xE2\x98\x83"));
    EXPECT_EQ(parsed->getInt("count"), 42);
    EXPECT_EQ(parsed->getDouble("ratio"), 0.25);
    EXPECT_TRUE(parsed->getBool("active"));
    EXPECT_TRUE(parsed->get("empty")->isNull());

    const std::string dumped = parsed->dump(2);
    auto reparsed = JsonValue::parse(dumped);
    EXPECT_TRUE(reparsed.has_value());
    EXPECT_EQ(*reparsed, *parsed);
}

TEST(json_rejects_malformed_input) {
    EXPECT_FALSE(JsonValue::parse("").has_value());
    EXPECT_FALSE(JsonValue::parse("{unquoted: 1}").has_value());
    EXPECT_FALSE(JsonValue::parse("[1, 2,]").has_value());
    EXPECT_FALSE(JsonValue::parse("{\"a\": 1} trailing").has_value());
}

TEST(config_defaults_save_load_and_env_key) {
    AppConfig cfg = AppConfig::defaults();
    cfg.ai.enabled = true;
    cfg.ai.provider = "openai";
    cfg.ai.model = "gpt-4o-mini";
    cfg.ai.apiKeyEnv = "TERMI_REX_TEST_KEY";
    cfg.mascot.style = "compact";
    cfg.voice.enabled = true;
    cfg.voice.autoSpeak = true;
    cfg.voice.sttCommand = "echo hello";
    cfg.showSidebar = false;
    cfg.commandAliases["dino"] = "rex";

    const fs::path tmpPath = fs::temp_directory_path() / "termi_rex_test_config.json";
    std::string err;
    EXPECT_TRUE(cfg.saveToFile(tmpPath, &err));

    auto loaded = AppConfig::loadFromFile(tmpPath);
    fs::remove(tmpPath);

    EXPECT_TRUE(loaded.has_value());
    EXPECT_TRUE(loaded->ai.enabled);
    EXPECT_EQ(loaded->ai.provider, std::string("openai"));
    EXPECT_EQ(loaded->ai.model, std::string("gpt-4o-mini"));
    EXPECT_EQ(loaded->mascot.style, std::string("compact"));
    EXPECT_TRUE(loaded->voice.autoSpeak);
    EXPECT_EQ(loaded->voice.sttCommand, std::string("echo hello"));
    EXPECT_FALSE(loaded->showSidebar);
    EXPECT_EQ(loaded->commandAliases.at("dino"), std::string("rex"));

#if !defined(_WIN32)
    setenv("TERMI_REX_TEST_KEY", "secret-from-env", 1);
    EXPECT_EQ(loaded->ai.resolveApiKey(), std::string("secret-from-env"));
    unsetenv("TERMI_REX_TEST_KEY");
#endif
}

TEST(command_parser_builtins_goto_and_aliases) {
    CommandParser parser({
        {"ask", "ai"},
        {"find", "search"},
        {"pet", "rex pet"},
    });

    {
        auto cmd = parser.parse("12");
        EXPECT_EQ(cmd.action, CommandAction::GotoLine);
        EXPECT_TRUE(cmd.lineNumber.has_value());
        EXPECT_EQ(*cmd.lineNumber, 12);
    }
    {
        auto cmd = parser.parse(":wq");
        EXPECT_EQ(cmd.action, CommandAction::WriteQuit);
    }
    {
        auto cmd = parser.parse("q!");
        EXPECT_EQ(cmd.action, CommandAction::ForceQuit);
    }
    {
        auto cmd = parser.parse("ask \"What is my plan?\"");
        EXPECT_EQ(cmd.action, CommandAction::AskAi);
        EXPECT_EQ(cmd.argument, std::string("\"What is my plan?\""));
        EXPECT_EQ(cmd.tokens.size(), 1u);
        EXPECT_EQ(cmd.tokens[0], std::string("What is my plan?"));
    }
    {
        auto cmd = parser.parse("import \"my note.txt\" \"Sprint Plan\"");
        EXPECT_EQ(cmd.action, CommandAction::ImportFile);
        EXPECT_EQ(cmd.tokens.size(), 2u);
        EXPECT_EQ(cmd.tokens[0], std::string("my note.txt"));
        EXPECT_EQ(cmd.tokens[1], std::string("Sprint Plan"));
    }
    {
        auto cmd = parser.parse("pet");
        EXPECT_EQ(cmd.action, CommandAction::Mascot);
        EXPECT_EQ(cmd.tokens.size(), 1u);
        EXPECT_EQ(cmd.tokens[0], std::string("pet"));
    }
    {
        auto cmd = parser.parse("find sqlite");
        EXPECT_EQ(cmd.action, CommandAction::SearchNotes);
        EXPECT_EQ(cmd.argument, std::string("sqlite"));
    }
    {
        auto cmd = parser.parse("voice auto");
        EXPECT_EQ(cmd.action, CommandAction::Voice);
        EXPECT_EQ(cmd.tokens.size(), 1u);
        EXPECT_EQ(cmd.tokens[0], std::string("auto"));
    }
    {
        auto cmd = parser.parse("files");
        EXPECT_EQ(cmd.action, CommandAction::Sidebar);
    }
    {
        auto cmd = parser.parse("bn");
        EXPECT_EQ(cmd.action, CommandAction::BufferNext);
    }
    {
        auto cmd = parser.parse("bp");
        EXPECT_EQ(cmd.action, CommandAction::BufferPrev);
    }
    {
        auto cmd = parser.parse("bd!");
        EXPECT_EQ(cmd.action, CommandAction::BufferClose);
    }
    {
        auto cmd = parser.parse("buffers");
        EXPECT_EQ(cmd.action, CommandAction::BufferList);
    }
    {
        auto cmd = parser.parse("setup");
        EXPECT_EQ(cmd.action, CommandAction::Setup);
    }
    {
        auto cmd = parser.parse("nonexistent");
        EXPECT_EQ(cmd.action, CommandAction::Unknown);
    }
}

TEST(setup_wizard_saves_user_choices) {
    const fs::path dbDir = fs::temp_directory_path() / "termi_rex_wizard_db";
    const fs::path cfgPath = fs::temp_directory_path() / "termi_rex_wizard_cfg.json";
    fs::remove(cfgPath);

    DetectedLocalAi detected;
    detected.hasOllama = true;
    detected.ollamaModels = parseOllamaListOutput(
        "NAME             ID              SIZE      MODIFIED\n"
        "qwen3.5:4b       d8b0f5e9760c    3.3 GB    2 months ago\n"
        "gemma3:latest    a2af6cc3eb7f    3.3 GB    5 months ago\n");
    EXPECT_EQ(detected.ollamaModels.size(), 2u);
    EXPECT_EQ(detected.ollamaModels[0], std::string("qwen3.5:4b"));

    std::istringstream input(
        dbDir.string() + "\n"   // db path (appends notes.db)
        "y\n"                   // show sidebar
        "2\n"                   // ollama
        "1\n"                   // pick first detected model (qwen3.5:4b)
        "y\n"                   // enable voice
        "y\n"                   // auto-speak
        "y\n"                   // enable mascot
        "Rexy\n"                // mascot name
        "dino\n");              // style
    std::ostringstream output;

    AppConfig cfg = runSetupWizard(AppConfig::defaults(), cfgPath, input, output, false, &detected);
    EXPECT_TRUE(cfg.ai.enabled);
    EXPECT_EQ(cfg.ai.provider, std::string("ollama"));
    EXPECT_EQ(cfg.ai.model, std::string("qwen3.5:4b"));
    EXPECT_TRUE(cfg.voice.autoSpeak);
    EXPECT_EQ(cfg.mascot.name, std::string("Rexy"));
    EXPECT_TRUE(cfg.databasePath.ends_with("notes.db"));
    EXPECT_TRUE(fs::exists(cfgPath));
    fs::remove(cfgPath);

    // Cloud provider asks directly for API key and stores it.
    std::istringstream cloudIn(
        dbDir.string() + "\n"
        "y\n"
        "3\n"
        "gpt-4o-mini\n"
        "sk-test-123\n"
        "n\n"
        "n\n");
    std::ostringstream cloudOut;
    AppConfig cloudCfg = runSetupWizard(AppConfig::defaults(), cfgPath, cloudIn, cloudOut, false, &detected);
    EXPECT_EQ(cloudCfg.ai.provider, std::string("openai"));
    EXPECT_EQ(cloudCfg.ai.apiKey, std::string("sk-test-123"));
    EXPECT_EQ(cloudCfg.ai.resolveApiKey(), std::string("sk-test-123"));

    // Switching back to Ollama must reset endpoint and clear cloud API key.
    std::istringstream backToOllama(
        dbDir.string() + "\n"
        "y\n"
        "2\n"
        "1\n"
        "n\n"
        "n\n");
    std::ostringstream ollamaOut;
    AppConfig ollamaCfg = runSetupWizard(cloudCfg, cfgPath, backToOllama, ollamaOut, false, &detected);
    EXPECT_EQ(ollamaCfg.ai.provider, std::string("ollama"));
    EXPECT_EQ(ollamaCfg.ai.endpoint, std::string("http://localhost:11434/api/chat"));
    EXPECT_EQ(ollamaCfg.ai.apiKey, std::string(""));
    EXPECT_EQ(ollamaCfg.ai.apiKeyEnv, std::string(""));
    fs::remove(cfgPath);
}
