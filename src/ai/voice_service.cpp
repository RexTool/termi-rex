#include "ai/voice_service.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <utility>

#if !defined(_WIN32)
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace termi_rex::ai {

namespace {

std::string trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return std::string(sv);
}

std::string defaultTtsCommand() {
#if defined(__APPLE__)
    return "say \"$TERMI_REX_SPEECH\"";
#elif defined(__linux__)
    return "if command -v espeak-ng >/dev/null 2>&1; then espeak-ng \"$TERMI_REX_SPEECH\"; "
           "elif command -v spd-say >/dev/null 2>&1; then spd-say \"$TERMI_REX_SPEECH\"; "
           "else exit 127; fi";
#else
    return {};
#endif
}

std::string replaceAll(std::string s, std::string_view from, std::string_view to) {
    std::size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

std::expected<std::string, std::string> runShellCapture(
    const std::string& shellCmd,
    const std::string& speechText,
    int timeoutMs,
    std::atomic<int>& activePid) {
#if defined(_WIN32)
    (void)shellCmd;
    (void)speechText;
    (void)timeoutMs;
    (void)activePid;
    return std::unexpected("voice subprocesses are only supported on POSIX systems in this build");
#else
    int outPipe[2]{-1, -1};
    int errPipe[2]{-1, -1};
    if (pipe(outPipe) != 0 || pipe(errPipe) != 0) {
        for (int fd : {outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
            if (fd >= 0) close(fd);
        }
        return std::unexpected("failed to create pipes for voice command");
    }

    const pid_t pid = fork();
    if (pid < 0) {
        for (int fd : {outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
            close(fd);
        }
        return std::unexpected("failed to fork voice command");
    }

    if (pid == 0) {
        dup2(outPipe[1], STDOUT_FILENO);
        dup2(errPipe[1], STDERR_FILENO);
        for (int fd : {outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
            close(fd);
        }
        if (!speechText.empty()) {
            setenv("TERMI_REX_SPEECH", speechText.c_str(), 1);
        }
        execl("/bin/sh", "sh", "-c", shellCmd.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    activePid.store(static_cast<int>(pid));
    close(outPipe[1]);
    close(errPipe[1]);

    fcntl(outPipe[0], F_SETFL, O_NONBLOCK);
    fcntl(errPipe[0], F_SETFL, O_NONBLOCK);

    std::string stdoutData;
    std::string stderrData;
    bool outOpen = true;
    bool errOpen = true;
    bool timedOut = false;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (outOpen || errOpen) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (remaining.count() <= 0) {
            timedOut = true;
            break;
        }

        std::array<pollfd, 2> fds{};
        nfds_t nfds = 0;
        if (outOpen) fds[nfds++] = pollfd{outPipe[0], POLLIN, 0};
        if (errOpen) fds[nfds++] = pollfd{errPipe[0], POLLIN, 0};

        const int waitMs = static_cast<int>(std::min<long long>(remaining.count(), 200));
        if (poll(fds.data(), nfds, waitMs) < 0) continue;

        char buf[2048];
        for (nfds_t i = 0; i < nfds; ++i) {
            if (fds[i].revents & (POLLIN | POLLHUP)) {
                const ssize_t n = read(fds[i].fd, buf, sizeof(buf));
                if (n > 0) {
                    if (fds[i].fd == outPipe[0]) stdoutData.append(buf, static_cast<std::size_t>(n));
                    else stderrData.append(buf, static_cast<std::size_t>(n));
                } else if (n == 0) {
                    if (fds[i].fd == outPipe[0]) outOpen = false;
                    else errOpen = false;
                }
            }
        }
    }

    close(outPipe[0]);
    close(errPipe[0]);

    if (timedOut) {
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
        activePid.store(-1);
        return std::unexpected("voice command timed out");
    }

    int status = 0;
    waitpid(pid, &status, 0);
    activePid.store(-1);

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        const std::string err = trim(stderrData);
        return std::unexpected(err.empty() ? "voice command failed" : err);
    }
    return trim(stdoutData);
#endif
}

}  // namespace

VoiceService::VoiceService(core::VoiceConfig config) : config_(std::move(config)) {
    state_.store(config_.enabled ? VoiceState::Ready : VoiceState::Disabled);
}

VoiceService::~VoiceService() {
    stop();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void VoiceService::configure(core::VoiceConfig config) {
    stop();
    if (worker_.joinable()) {
        worker_.join();
    }
    std::lock_guard lock(mutex_);
    config_ = std::move(config);
    state_.store(config_.enabled ? VoiceState::Ready : VoiceState::Disabled);
}

bool VoiceService::hasTts() const {
    return !config_.ttsCommand.empty() || !defaultTtsCommand().empty();
}

bool VoiceService::hasStt() const {
    return !trim(config_.sttCommand).empty();
}

std::string VoiceService::statusLabel() const {
    if (!config_.enabled) return "off";
    switch (state_.load()) {
        case VoiceState::Disabled: return "off";
        case VoiceState::Speaking: return "speaking";
        case VoiceState::Listening: return "listening";
        case VoiceState::Ready:
            return config_.autoSpeak ? "auto" : "ready";
    }
    return "ready";
}

void VoiceService::stop() {
#if !defined(_WIN32)
    const int pid = activePid_.exchange(-1);
    if (pid > 0) {
        kill(static_cast<pid_t>(pid), SIGTERM);
    }
#endif
    if (config_.enabled) {
        state_.store(VoiceState::Ready);
    }
}

void VoiceService::speakAsync(std::string text, SpeakCallback onComplete) {
    if (!config_.enabled) {
        if (onComplete) onComplete(std::unexpected("voice is disabled"));
        return;
    }
    text = trim(text);
    if (text.empty()) {
        if (onComplete) onComplete(std::unexpected("nothing to speak"));
        return;
    }

    std::string cmd = trim(config_.ttsCommand);
    if (cmd.empty()) {
        cmd = defaultTtsCommand();
    } else {
        cmd = replaceAll(std::move(cmd), "{text}", "\"$TERMI_REX_SPEECH\"");
        if (cmd.find("TERMI_REX_SPEECH") == std::string::npos) {
            cmd += " \"$TERMI_REX_SPEECH\"";
        }
    }
    if (cmd.empty()) {
        if (onComplete) onComplete(std::unexpected("no TTS command configured"));
        return;
    }

    stop();
    if (worker_.joinable()) {
        worker_.join();
    }

    state_.store(VoiceState::Speaking);
    const int timeoutMs = config_.timeoutMs;

    worker_ = std::jthread([this,
                            cmd = std::move(cmd),
                            speech = std::move(text),
                            timeoutMs,
                            cb = std::move(onComplete)]() mutable {
        auto res = runShellCapture(cmd, speech, timeoutMs, activePid_);
        state_.store(config_.enabled ? VoiceState::Ready : VoiceState::Disabled);
        if (cb) {
            if (res) cb({});
            else cb(std::unexpected(res.error()));
        }
    });
}

void VoiceService::listenAsync(ListenCallback onComplete) {
    if (!config_.enabled) {
        if (onComplete) onComplete(std::unexpected("voice is disabled"));
        return;
    }
    const std::string cmd = trim(config_.sttCommand);
    if (cmd.empty()) {
        if (onComplete) {
            onComplete(std::unexpected(
                "No STT command configured. Set voice.stt_command in config.json (e.g. a whisper-cli script)."));
        }
        return;
    }

    stop();
    if (worker_.joinable()) {
        worker_.join();
    }

    state_.store(VoiceState::Listening);
    const int timeoutMs = config_.timeoutMs;

    worker_ = std::jthread([this, cmd, timeoutMs, cb = std::move(onComplete)]() mutable {
        auto res = runShellCapture(cmd, "", timeoutMs, activePid_);
        state_.store(config_.enabled ? VoiceState::Ready : VoiceState::Disabled);
        if (cb) {
            if (res && res->empty()) {
                cb(std::unexpected("no speech detected"));
            } else {
                cb(std::move(res));
            }
        }
    });
}

}  // namespace termi_rex::ai
