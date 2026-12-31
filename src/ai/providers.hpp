#pragma once

#include <memory>
#include <string>

#include "ai/ai_provider.hpp"
#include "ai/http_client.hpp"
#include "core/config.hpp"

namespace termi_rex::ai {

[[nodiscard]] std::string formatNotesContext(const AiRequest& request);
[[nodiscard]] std::string formatGroundedUserPrompt(const AiRequest& request);

[[nodiscard]] std::unique_ptr<AiProvider> createConfiguredProvider(
    const core::AiConfig& config,
    std::shared_ptr<HttpClient> httpClient = createDefaultHttpClient(),
    const AiProviderRegistry& registry = AiProviderRegistry::withBuiltins());

}  // namespace termi_rex::ai
