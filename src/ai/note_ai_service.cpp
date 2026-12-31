#include "ai/note_ai_service.hpp"

#include <algorithm>
#include <utility>

namespace termi_rex::ai {

NoteAiService::NoteAiService(
    const document::NoteStore& store,
    core::AiConfig config,
    std::unique_ptr<AiProvider> provider)
    : store_(store), config_(std::move(config)), provider_(std::move(provider)) {}

NoteAiService::~NoteAiService() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

bool NoteAiService::isEnabled() const {
    std::lock_guard lock(mutex_);
    return config_.enabled && provider_ != nullptr && provider_->isAvailable();
}

std::string NoteAiService::providerName() const {
    std::lock_guard lock(mutex_);
    return provider_ ? provider_->name() : "none";
}

void NoteAiService::reconfigure(core::AiConfig config, std::unique_ptr<AiProvider> provider) {
    if (worker_.joinable()) {
        worker_.join();
    }
    std::lock_guard lock(mutex_);
    config_ = std::move(config);
    provider_ = std::move(provider);
}

std::expected<AiResponse, std::string> NoteAiService::askSync(
    std::string_view question,
    std::optional<AiNoteContext> activeNote) const {
    if (question.empty()) {
        return std::unexpected("question cannot be empty");
    }

    AiRequest req;
    AiProvider* providerPtr = nullptr;
    int maxNotes = 5;

    {
        std::lock_guard lock(mutex_);
        if (!config_.enabled || !provider_) {
            return std::unexpected(
                "AI is disabled. Configure \"ai\" in config.json (e.g. ollama, openai, anthropic, gemini, command, or plugin).");
        }
        if (!provider_->isAvailable()) {
            return std::unexpected(
                "AI provider '" + provider_->name() + "' is missing credentials or configuration.");
        }
        req.question = std::string(question);
        req.systemPrompt = config_.systemPrompt;
        req.model = config_.model;
        req.temperature = config_.temperature;
        maxNotes = config_.maxContextNotes;
        providerPtr = provider_.get();
    }

    if (activeNote.has_value() && (!activeNote->content.empty() || !activeNote->title.empty())) {
        req.notes.push_back(*activeNote);
    }

    if (store_.isOpen()) {
        const std::optional<std::int64_t> activeId =
            (activeNote && activeNote->id > 0) ? std::optional<std::int64_t>(activeNote->id) : std::nullopt;
        const int remaining = std::max(0, maxNotes - static_cast<int>(req.notes.size()));
        if (remaining > 0) {
            if (auto relevant = store_.retrieveRelevantNotes(question, remaining, activeId)) {
                for (const auto& note : *relevant) {
                    req.notes.push_back(AiNoteContext{note.id, note.title, note.content});
                }
            }
        }
    }

    return providerPtr->complete(req);
}

void NoteAiService::askAsync(
    std::string question,
    std::optional<AiNoteContext> activeNote,
    Callback onComplete) {
    if (busy_.exchange(true)) {
        if (onComplete) {
            onComplete(std::unexpected("AI request already in progress"));
        }
        return;
    }

    if (worker_.joinable()) {
        worker_.join();
    }

    worker_ = std::jthread([this,
                            q = std::move(question),
                            active = std::move(activeNote),
                            cb = std::move(onComplete)]() mutable {
        auto result = askSync(q, std::move(active));
        busy_.store(false);
        if (cb) {
            cb(std::move(result));
        }
    });
}

}  // namespace termi_rex::ai
