#pragma once

#include <atomic>
#include <expected>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "core/config.hpp"

namespace termi_rex::ai {

enum class VoiceState {
    Disabled,
    Ready,
    Speaking,
    Listening,
};

class VoiceService {
public:
    explicit VoiceService(core::VoiceConfig config = {});
    ~VoiceService();

    VoiceService(const VoiceService&) = delete;
    VoiceService& operator=(const VoiceService&) = delete;

    void configure(core::VoiceConfig config);
    [[nodiscard]] const core::VoiceConfig& config() const { return config_; }

    [[nodiscard]] bool isEnabled() const { return config_.enabled; }
    [[nodiscard]] bool autoSpeak() const { return config_.enabled && config_.autoSpeak; }
    void setAutoSpeak(bool enabled) { config_.autoSpeak = enabled; }
    void setEnabled(bool enabled) { config_.enabled = enabled; }

    [[nodiscard]] bool hasTts() const;
    [[nodiscard]] bool hasStt() const;
    [[nodiscard]] VoiceState state() const { return state_.load(); }
    [[nodiscard]] std::string statusLabel() const;

    using SpeakCallback = std::function<void(std::expected<void, std::string>)>;
    using ListenCallback = std::function<void(std::expected<std::string, std::string>)>;

    void speakAsync(std::string text, SpeakCallback onComplete = {});
    void listenAsync(ListenCallback onComplete);
    void stop();

private:
    core::VoiceConfig config_;
    std::atomic<VoiceState> state_{VoiceState::Ready};
    std::atomic<int> activePid_{-1};
    mutable std::mutex mutex_;
    std::jthread worker_;
};

}  // namespace termi_rex::ai
