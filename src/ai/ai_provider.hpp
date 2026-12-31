#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/config.hpp"

namespace termi_rex::ai {

class HttpClient;

struct AiNoteContext {
    std::int64_t id = 0;
    std::string title;
    std::string content;
};

struct AiRequest {
    std::string question;
    std::string systemPrompt;
    std::string model;
    double temperature = 0.2;
    std::vector<AiNoteContext> notes;
};

struct AiResponse {
    std::string answer;
    std::string providerName;
    std::vector<std::string> citedNotes;
};

class AiProvider {
public:
    virtual ~AiProvider() = default;

    [[nodiscard]] virtual std::string name() const = 0;
    [[nodiscard]] virtual bool isAvailable() const = 0;
    [[nodiscard]] virtual std::expected<AiResponse, std::string> complete(
        const AiRequest& request) = 0;
};

using AiProviderFactory = std::function<std::unique_ptr<AiProvider>(
    const core::AiConfig& config,
    std::shared_ptr<HttpClient> httpClient)>;

class AiProviderRegistry {
public:
    void registerProvider(std::string name, AiProviderFactory factory);
    [[nodiscard]] bool hasProvider(std::string_view name) const;
    [[nodiscard]] std::unique_ptr<AiProvider> create(
        std::string_view name,
        const core::AiConfig& config,
        std::shared_ptr<HttpClient> httpClient) const;

    static AiProviderRegistry withBuiltins();

private:
    std::map<std::string, AiProviderFactory, std::less<>> factories_;
};

// Optional C ABI for external dynamic library plugins (.dylib / .so).
// Export these symbols from a shared library and set ai.provider = "plugin"
// and ai.plugin_path = "/path/to/plugin.dylib" in config.json.
extern "C" {
using TermiRexPluginNameFn = const char* (*)();
using TermiRexPluginCompleteFn = char* (*)(
    const char* requestJson,
    char* errorBuffer,
    std::size_t errorBufferSize);
using TermiRexPluginFreeFn = void (*)(char* ptr);
}

}  // namespace termi_rex::ai
