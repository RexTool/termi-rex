#include "test_framework.hpp"

#include <future>
#include <memory>
#include <string>

#include "ai/ai_provider.hpp"
#include "ai/http_client.hpp"
#include "ai/note_ai_service.hpp"
#include "ai/providers.hpp"
#include "ai/voice_service.hpp"
#include "core/config.hpp"
#include "core/json.hpp"
#include "document/note_store.hpp"

using namespace termi_rex;

namespace {

class MockHttpClient final : public ai::HttpClient {
public:
    ai::HttpRequest lastRequest;
    std::expected<ai::HttpResponse, std::string> nextResponse =
        ai::HttpResponse{200, "{}"};

    std::expected<ai::HttpResponse, std::string> postJson(const ai::HttpRequest& request) override {
        lastRequest = request;
        return nextResponse;
    }
};

class CustomEchoProvider final : public ai::AiProvider {
public:
    std::string name() const override { return "custom-echo"; }
    bool isAvailable() const override { return true; }
    std::expected<ai::AiResponse, std::string> complete(const ai::AiRequest& request) override {
        return ai::AiResponse{
            "Custom answer for: " + request.question + " (notes=" + std::to_string(request.notes.size()) + ")",
            name(),
            {},
        };
    }
};

}  // namespace

TEST(ai_is_optional_when_disabled) {
    document::NoteStore store;
    EXPECT_TRUE(store.openInMemory().has_value());

    core::AiConfig cfg;
    cfg.enabled = false;
    cfg.provider = "none";

    auto provider = ai::createConfiguredProvider(cfg);
    EXPECT_TRUE(provider == nullptr);

    ai::NoteAiService service(store, cfg, std::move(provider));
    EXPECT_FALSE(service.isEnabled());
    auto res = service.askSync("What is in my notes?");
    EXPECT_FALSE(res.has_value());
}

TEST(ai_openai_provider_grounds_notes_via_http) {
    document::NoteStore store;
    EXPECT_TRUE(store.openInMemory().has_value());
    EXPECT_TRUE(store.createNote("Release Checklist", "Run ctest before tagging v1.0").has_value());

    auto mockHttp = std::make_shared<MockHttpClient>();
    mockHttp->nextResponse = ai::HttpResponse{
        200,
        R"({"choices":[{"message":{"content":"Run ctest before tagging v1.0 [Note #1]."}}]})",
    };

    core::AiConfig cfg;
    cfg.enabled = true;
    cfg.provider = "openai";
    cfg.apiKey = "test-key";
    cfg.model = "gpt-4o-mini";

    auto provider = ai::createConfiguredProvider(cfg, mockHttp);
    EXPECT_TRUE(provider != nullptr);
    EXPECT_TRUE(provider->isAvailable());

    ai::NoteAiService service(store, cfg, std::move(provider));
    auto res = service.askSync("How do we verify a release?");
    EXPECT_TRUE(res.has_value());
    EXPECT_EQ(res->providerName, std::string("openai"));
    EXPECT_TRUE(res->answer.find("Run ctest") != std::string::npos);
    EXPECT_EQ(mockHttp->lastRequest.headers.at("Authorization"), std::string("Bearer test-key"));
    EXPECT_TRUE(mockHttp->lastRequest.body.find("Release Checklist") != std::string::npos);
}

TEST(ai_anthropic_gemini_and_ollama_providers) {
    // Anthropic
    {
        auto http = std::make_shared<MockHttpClient>();
        http->nextResponse = ai::HttpResponse{200, R"({"content":[{"type":"text","text":"Claude reply"}]})"};
        core::AiConfig cfg;
        cfg.enabled = true;
        cfg.provider = "anthropic";
        cfg.apiKey = "ant-key";
        auto p = ai::createConfiguredProvider(cfg, http);
        auto res = p->complete(ai::AiRequest{"hi", "sys", "", 0.2, {}});
        EXPECT_TRUE(res.has_value());
        EXPECT_EQ(res->answer, std::string("Claude reply"));
        EXPECT_EQ(http->lastRequest.headers.at("x-api-key"), std::string("ant-key"));
    }

    // Gemini
    {
        auto http = std::make_shared<MockHttpClient>();
        http->nextResponse = ai::HttpResponse{
            200, R"({"candidates":[{"content":{"parts":[{"text":"Gemini reply"}]}}]})"};
        core::AiConfig cfg;
        cfg.enabled = true;
        cfg.provider = "gemini";
        cfg.apiKey = "gem-key";
        auto p = ai::createConfiguredProvider(cfg, http);
        auto res = p->complete(ai::AiRequest{"hi", "sys", "", 0.2, {}});
        EXPECT_TRUE(res.has_value());
        EXPECT_EQ(res->answer, std::string("Gemini reply"));
        EXPECT_EQ(http->lastRequest.headers.at("x-goog-api-key"), std::string("gem-key"));
    }

    // Ollama (local server)
    {
        auto http = std::make_shared<MockHttpClient>();
        http->nextResponse = ai::HttpResponse{200, R"({"message":{"content":"Local llama reply"}})"};
        core::AiConfig cfg;
        cfg.enabled = true;
        cfg.provider = "ollama";
        cfg.model = "llama3.2";
        auto p = ai::createConfiguredProvider(cfg, http);
        auto res = p->complete(ai::AiRequest{"hi", "sys", "", 0.2, {}});
        EXPECT_TRUE(res.has_value());
        EXPECT_EQ(res->answer, std::string("Local llama reply"));
        EXPECT_EQ(http->lastRequest.url, std::string("http://localhost:11434/api/chat"));
    }
}

TEST(ai_custom_registry_provider_works_without_core_changes) {
    auto registry = ai::AiProviderRegistry::withBuiltins();
    registry.registerProvider("my-custom", [](const core::AiConfig&, std::shared_ptr<ai::HttpClient>) {
        return std::make_unique<CustomEchoProvider>();
    });

    core::AiConfig cfg;
    cfg.enabled = true;
    cfg.provider = "my-custom";

    auto provider = ai::createConfiguredProvider(cfg, nullptr, registry);
    EXPECT_TRUE(provider != nullptr);
    EXPECT_EQ(provider->name(), std::string("custom-echo"));

    document::NoteStore store;
    EXPECT_TRUE(store.openInMemory().has_value());
    EXPECT_TRUE(store.createNote("Note A", "Alpha beta").has_value());

    ai::NoteAiService service(store, cfg, std::move(provider));
    std::promise<std::expected<ai::AiResponse, std::string>> promise;
    auto future = promise.get_future();
    service.askAsync("test?", std::nullopt, [&](auto result) {
        promise.set_value(std::move(result));
    });

    auto asyncRes = future.get();
    EXPECT_TRUE(asyncRes.has_value());
    EXPECT_TRUE(asyncRes->answer.find("notes=1") != std::string::npos);
}

#if !defined(_WIN32)
TEST(ai_command_provider_template_and_json_modes_safe_from_injection) {
    // Template mode with shell metacharacters in note content
    {
        core::AiConfig cfg;
        cfg.enabled = true;
        cfg.provider = "local";
        cfg.command = "printf '%s' {question}";

        auto p = ai::createConfiguredProvider(cfg);
        EXPECT_TRUE(p != nullptr);

        ai::AiRequest req;
        req.question = "$(touch /tmp/should_not_execute) hello";
        auto res = p->complete(req);
        EXPECT_TRUE(res.has_value());
        EXPECT_EQ(res->answer, req.question);
    }

    // Stdin JSON protocol mode
    {
        core::AiConfig cfg;
        cfg.enabled = true;
        cfg.provider = "command";
        cfg.command = "cat";

        auto p = ai::createConfiguredProvider(cfg);
        ai::AiRequest req;
        req.question = "What is stored?";
        req.notes.push_back(ai::AiNoteContext{1, "Title", "Body"});
        auto res = p->complete(req);
        EXPECT_TRUE(res.has_value());
        auto echoed = core::JsonValue::parse(res->answer);
        EXPECT_TRUE(echoed.has_value());
        EXPECT_EQ(echoed->getString("question"), std::string("What is stored?"));
    }
}

TEST(ai_dynamic_plugin_provider_loads_shared_library) {
    core::AiConfig cfg;
    cfg.enabled = true;
    cfg.provider = "plugin";
    cfg.pluginPath = TERMI_REX_TEST_PLUGIN_PATH;

    auto p = ai::createConfiguredProvider(cfg);
    EXPECT_TRUE(p != nullptr);
    EXPECT_TRUE(p->isAvailable());
    EXPECT_EQ(p->name(), std::string("sample-plugin"));

    auto res = p->complete(ai::AiRequest{"hello plugin", "", "", 0.2, {}});
    EXPECT_TRUE(res.has_value());
    EXPECT_EQ(res->answer, std::string("Plugin echoed: hello plugin"));
}

TEST(voice_service_tts_and_stt_commands) {
    core::VoiceConfig vcfg;
    vcfg.enabled = true;
    vcfg.autoSpeak = true;
    vcfg.ttsCommand = "printf '%s' {text} >/dev/null";
    vcfg.sttCommand = "printf 'summarize my notes'";

    ai::VoiceService voice(vcfg);
    EXPECT_TRUE(voice.isEnabled());
    EXPECT_TRUE(voice.autoSpeak());
    EXPECT_TRUE(voice.hasTts());
    EXPECT_TRUE(voice.hasStt());
    EXPECT_EQ(voice.statusLabel(), std::string("auto"));

    std::promise<std::expected<void, std::string>> speakPromise;
    auto speakFuture = speakPromise.get_future();
    voice.speakAsync("Hello Rex", [&](auto res) { speakPromise.set_value(std::move(res)); });
    EXPECT_TRUE(speakFuture.get().has_value());

    std::promise<std::expected<std::string, std::string>> listenPromise;
    auto listenFuture = listenPromise.get_future();
    voice.listenAsync([&](auto res) { listenPromise.set_value(std::move(res)); });
    auto listened = listenFuture.get();
    EXPECT_TRUE(listened.has_value());
    EXPECT_EQ(*listened, std::string("summarize my notes"));
}
#endif
