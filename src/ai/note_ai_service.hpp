#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "ai/ai_provider.hpp"
#include "core/config.hpp"
#include "document/note_store.hpp"

namespace termi_rex::ai {

class NoteAiService {
public:
    NoteAiService(
        const document::NoteStore& store,
        core::AiConfig config,
        std::unique_ptr<AiProvider> provider);
    ~NoteAiService();

    NoteAiService(const NoteAiService&) = delete;
    NoteAiService& operator=(const NoteAiService&) = delete;

    [[nodiscard]] bool isEnabled() const;
    [[nodiscard]] bool isBusy() const { return busy_.load(); }
    [[nodiscard]] std::string providerName() const;

    [[nodiscard]] std::expected<AiResponse, std::string> askSync(
        std::string_view question,
        std::optional<AiNoteContext> activeNote = std::nullopt) const;

    using Callback = std::function<void(std::expected<AiResponse, std::string>)>;
    void askAsync(
        std::string question,
        std::optional<AiNoteContext> activeNote,
        Callback onComplete);

    void reconfigure(core::AiConfig config, std::unique_ptr<AiProvider> provider);

private:
    const document::NoteStore& store_;
    mutable std::mutex mutex_;
    core::AiConfig config_;
    std::unique_ptr<AiProvider> provider_;
    std::atomic<bool> busy_{false};
    std::jthread worker_;
};

}  // namespace termi_rex::ai
