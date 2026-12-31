#include "ai/providers.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <sstream>
#include <thread>
#include <utility>

#if !defined(_WIN32)
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "core/json.hpp"

namespace termi_rex::ai {

using core::JsonValue;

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

std::vector<std::string> collectCitedNotes(const AiRequest& request) {
    std::vector<std::string> cited;
    cited.reserve(request.notes.size());
    for (const auto& note : request.notes) {
        if (note.id > 0) {
            cited.push_back("#" + std::to_string(note.id) + " " + note.title);
        } else if (!note.title.empty()) {
            cited.push_back(note.title);
        }
    }
    return cited;
}

std::string extractHttpErrorDetail(std::string_view body, long statusCode) {
    if (auto parsed = JsonValue::parse(body)) {
        if (const auto* errObj = parsed->get("error")) {
            if (errObj->isObject()) {
                const auto msg = errObj->getString("message");
                if (!msg.empty()) return msg;
            } else if (errObj->isString() && !errObj->asString().empty()) {
                return errObj->asString();
            }
        }
        const auto msg = parsed->getString("message");
        if (!msg.empty()) return msg;
    }
    return "HTTP status " + std::to_string(statusCode);
}

JsonValue buildRequestPayloadJson(const AiRequest& request) {
    JsonValue::Array notesArr;
    for (const auto& note : request.notes) {
        notesArr.emplace_back(JsonValue::Object{
            {"id", JsonValue(note.id)},
            {"title", JsonValue(note.title)},
            {"content", JsonValue(note.content)},
        });
    }
    return JsonValue(JsonValue::Object{
        {"question", JsonValue(request.question)},
        {"system_prompt", JsonValue(request.systemPrompt)},
        {"model", JsonValue(request.model)},
        {"temperature", JsonValue(request.temperature)},
        {"prompt", JsonValue(formatGroundedUserPrompt(request))},
        {"context", JsonValue(formatNotesContext(request))},
        {"notes", JsonValue(std::move(notesArr))},
    });
}

// ---------------------------------------------------------------------------
// OpenAI-compatible HTTP provider (OpenAI, Groq, OpenRouter, LM Studio, vLLM)
// ---------------------------------------------------------------------------
class OpenAiCompatibleProvider final : public AiProvider {
public:
    OpenAiCompatibleProvider(core::AiConfig cfg, std::shared_ptr<HttpClient> http)
        : config_(std::move(cfg)), http_(std::move(http)) {
        if (config_.endpoint.empty()) {
            config_.endpoint = "https://api.openai.com/v1/chat/completions";
        }
        if (config_.model.empty()) {
            config_.model = "gpt-4o-mini";
        }
    }

    std::string name() const override { return "openai"; }

    bool isAvailable() const override {
        return http_ != nullptr && !config_.endpoint.empty() && !config_.model.empty();
    }

    std::expected<AiResponse, std::string> complete(const AiRequest& request) override {
        if (!isAvailable()) {
            return std::unexpected("OpenAI-compatible provider is not configured");
        }

        const std::string model = request.model.empty() ? config_.model : request.model;
        JsonValue::Array messages;
        if (!request.systemPrompt.empty()) {
            messages.emplace_back(JsonValue::Object{
                {"role", JsonValue("system")},
                {"content", JsonValue(request.systemPrompt)},
            });
        }
        messages.emplace_back(JsonValue::Object{
            {"role", JsonValue("user")},
            {"content", JsonValue(formatGroundedUserPrompt(request))},
        });

        JsonValue payload(JsonValue::Object{
            {"model", JsonValue(model)},
            {"temperature", JsonValue(request.temperature)},
            {"messages", JsonValue(std::move(messages))},
        });

        HttpRequest httpReq;
        httpReq.url = config_.endpoint;
        httpReq.body = payload.dump();
        httpReq.timeoutMs = config_.timeoutMs;
        httpReq.headers = config_.headers;
        if (const auto key = config_.resolveApiKey(); !key.empty()) {
            httpReq.headers["Authorization"] = "Bearer " + key;
        }

        auto resp = http_->postJson(httpReq);
        if (!resp) {
            std::string err = resp.error();
            if (err.find("timed out") != std::string::npos) {
                err += " — the AI service may still be loading the model. Try again in a moment, or increase ai.timeout_ms in config.json.";
            }
            return std::unexpected(err);
        }
        if (resp->statusCode < 200 || resp->statusCode >= 300) {
            return std::unexpected(extractHttpErrorDetail(resp->body, resp->statusCode));
        }

        auto json = JsonValue::parse(resp->body);
        if (!json) return std::unexpected(json.error());

        const auto* choices = json->get("choices");
        const auto* arr = choices ? choices->asArray() : nullptr;
        if (!arr || arr->empty()) {
            return std::unexpected("response missing choices");
        }
        const auto* message = (*arr)[0].get("message");
        const std::string answer = message ? trim(message->getString("content")) : std::string{};
        if (answer.empty()) {
            return std::unexpected("response contained empty answer");
        }

        return AiResponse{answer, name(), collectCitedNotes(request)};
    }

private:
    core::AiConfig config_;
    std::shared_ptr<HttpClient> http_;
};

// ---------------------------------------------------------------------------
// Anthropic Messages HTTP provider
// ---------------------------------------------------------------------------
class AnthropicProvider final : public AiProvider {
public:
    AnthropicProvider(core::AiConfig cfg, std::shared_ptr<HttpClient> http)
        : config_(std::move(cfg)), http_(std::move(http)) {
        if (config_.endpoint.empty()) {
            config_.endpoint = "https://api.anthropic.com/v1/messages";
        }
        if (config_.model.empty()) {
            config_.model = "claude-3-5-sonnet-latest";
        }
    }

    std::string name() const override { return "anthropic"; }

    bool isAvailable() const override {
        return http_ != nullptr && !config_.resolveApiKey().empty();
    }

    std::expected<AiResponse, std::string> complete(const AiRequest& request) override {
        const std::string apiKey = config_.resolveApiKey();
        if (apiKey.empty()) {
            return std::unexpected("Anthropic API key is missing (set api_key or api_key_env)");
        }

        const std::string model = request.model.empty() ? config_.model : request.model;
        JsonValue::Array messages;
        messages.emplace_back(JsonValue::Object{
            {"role", JsonValue("user")},
            {"content", JsonValue(formatGroundedUserPrompt(request))},
        });

        JsonValue::Object obj{
            {"model", JsonValue(model)},
            {"max_tokens", JsonValue(1024)},
            {"temperature", JsonValue(request.temperature)},
            {"messages", JsonValue(std::move(messages))},
        };
        if (!request.systemPrompt.empty()) {
            obj["system"] = JsonValue(request.systemPrompt);
        }

        HttpRequest httpReq;
        httpReq.url = config_.endpoint;
        httpReq.body = JsonValue(std::move(obj)).dump();
        httpReq.timeoutMs = config_.timeoutMs;
        httpReq.headers = config_.headers;
        httpReq.headers["x-api-key"] = apiKey;
        if (!httpReq.headers.contains("anthropic-version")) {
            httpReq.headers["anthropic-version"] = "2023-06-01";
        }

        auto resp = http_->postJson(httpReq);
        if (!resp) {
            std::string err = resp.error();
            if (err.find("timed out") != std::string::npos) {
                err += " — the AI service may still be loading the model. Try again in a moment, or increase ai.timeout_ms in config.json.";
            }
            return std::unexpected(err);
        }
        if (resp->statusCode < 200 || resp->statusCode >= 300) {
            return std::unexpected(extractHttpErrorDetail(resp->body, resp->statusCode));
        }

        auto json = JsonValue::parse(resp->body);
        if (!json) return std::unexpected(json.error());

        const auto* content = json->get("content");
        const auto* arr = content ? content->asArray() : nullptr;
        if (!arr || arr->empty()) {
            return std::unexpected("response missing content blocks");
        }
        std::string answer;
        for (const auto& block : *arr) {
            if (block.getString("type") == "text") {
                if (!answer.empty()) answer += '\n';
                answer += block.getString("text");
            }
        }
        answer = trim(answer);
        if (answer.empty()) {
            return std::unexpected("response contained empty answer");
        }

        return AiResponse{answer, name(), collectCitedNotes(request)};
    }

private:
    core::AiConfig config_;
    std::shared_ptr<HttpClient> http_;
};

// ---------------------------------------------------------------------------
// Google Gemini HTTP provider
// ---------------------------------------------------------------------------
class GeminiProvider final : public AiProvider {
public:
    GeminiProvider(core::AiConfig cfg, std::shared_ptr<HttpClient> http)
        : config_(std::move(cfg)), http_(std::move(http)) {
        if (config_.model.empty()) {
            config_.model = "gemini-2.5-flash";
        }
        if (config_.endpoint.empty()) {
            config_.endpoint =
                "https://generativelanguage.googleapis.com/v1beta/models/" +
                config_.model + ":generateContent";
        }
    }

    std::string name() const override { return "gemini"; }

    bool isAvailable() const override {
        return http_ != nullptr && !config_.resolveApiKey().empty();
    }

    std::expected<AiResponse, std::string> complete(const AiRequest& request) override {
        const std::string apiKey = config_.resolveApiKey();
        if (apiKey.empty()) {
            return std::unexpected("Gemini API key is missing (set api_key or api_key_env)");
        }

        JsonValue::Object payloadObj{
            {"contents",
             JsonValue(JsonValue::Array{
                 JsonValue(JsonValue::Object{
                     {"role", JsonValue("user")},
                     {"parts",
                      JsonValue(JsonValue::Array{
                          JsonValue(JsonValue::Object{
                              {"text", JsonValue(formatGroundedUserPrompt(request))},
                          }),
                      })},
                 }),
             })},
            {"generationConfig",
             JsonValue(JsonValue::Object{
                 {"temperature", JsonValue(request.temperature)},
             })},
        };
        if (!request.systemPrompt.empty()) {
            payloadObj["systemInstruction"] = JsonValue(JsonValue::Object{
                {"parts",
                 JsonValue(JsonValue::Array{
                     JsonValue(JsonValue::Object{{"text", JsonValue(request.systemPrompt)}}),
                 })},
            });
        }

        HttpRequest httpReq;
        httpReq.url = config_.endpoint;
        httpReq.body = JsonValue(std::move(payloadObj)).dump();
        httpReq.timeoutMs = config_.timeoutMs;
        httpReq.headers = config_.headers;
        httpReq.headers["x-goog-api-key"] = apiKey;

        auto resp = http_->postJson(httpReq);
        if (!resp) {
            std::string err = resp.error();
            if (err.find("timed out") != std::string::npos) {
                err += " — the AI service may still be loading the model. Try again in a moment, or increase ai.timeout_ms in config.json.";
            }
            return std::unexpected(err);
        }
        if (resp->statusCode < 200 || resp->statusCode >= 300) {
            return std::unexpected(extractHttpErrorDetail(resp->body, resp->statusCode));
        }

        auto json = JsonValue::parse(resp->body);
        if (!json) return std::unexpected(json.error());

        const auto* candidates = json->get("candidates");
        const auto* arr = candidates ? candidates->asArray() : nullptr;
        if (!arr || arr->empty()) {
            return std::unexpected("response missing candidates");
        }
        const auto* content = (*arr)[0].get("content");
        const auto* parts = content ? content->get("parts") : nullptr;
        const auto* partsArr = parts ? parts->asArray() : nullptr;
        if (!partsArr || partsArr->empty()) {
            return std::unexpected("response missing parts");
        }
        const std::string answer = trim((*partsArr)[0].getString("text"));
        if (answer.empty()) {
            return std::unexpected("response contained empty answer");
        }

        return AiResponse{answer, name(), collectCitedNotes(request)};
    }

private:
    core::AiConfig config_;
    std::shared_ptr<HttpClient> http_;
};

// ---------------------------------------------------------------------------
// Local Ollama HTTP provider (http://localhost:11434/api/chat)
// ---------------------------------------------------------------------------
class OllamaProvider final : public AiProvider {
public:
    OllamaProvider(core::AiConfig cfg, std::shared_ptr<HttpClient> http)
        : config_(std::move(cfg)), http_(std::move(http)) {
        if (config_.endpoint.empty()) {
            config_.endpoint = "http://localhost:11434/api/chat";
        }
        if (config_.model.empty()) {
            config_.model = "llama3.2";
        }
    }

    std::string name() const override { return "ollama"; }
    bool isAvailable() const override { return http_ != nullptr && !config_.model.empty(); }

    std::expected<AiResponse, std::string> complete(const AiRequest& request) override {
        const std::string model = request.model.empty() ? config_.model : request.model;
        JsonValue::Array messages;
        if (!request.systemPrompt.empty()) {
            messages.emplace_back(JsonValue::Object{
                {"role", JsonValue("system")},
                {"content", JsonValue(request.systemPrompt)},
            });
        }
        messages.emplace_back(JsonValue::Object{
            {"role", JsonValue("user")},
            {"content", JsonValue(formatGroundedUserPrompt(request))},
        });

        JsonValue payload(JsonValue::Object{
            {"model", JsonValue(model)},
            {"stream", JsonValue(false)},
            {"messages", JsonValue(std::move(messages))},
            {"options", JsonValue(JsonValue::Object{{"temperature", JsonValue(request.temperature)}})},
        });

        HttpRequest httpReq;
        httpReq.url = config_.endpoint;
        httpReq.body = payload.dump();
        httpReq.timeoutMs = config_.timeoutMs;
        httpReq.headers = config_.headers;

        auto resp = http_->postJson(httpReq);
        if (!resp) {
            std::string err = resp.error();
            if (err.find("timed out") != std::string::npos) {
                err += " — the AI service may still be loading the model. Try again in a moment, or increase ai.timeout_ms in config.json.";
            }
            return std::unexpected(err);
        }
        if (resp->statusCode < 200 || resp->statusCode >= 300) {
            return std::unexpected(extractHttpErrorDetail(resp->body, resp->statusCode));
        }

        auto json = JsonValue::parse(resp->body);
        if (!json) return std::unexpected(json.error());

        std::string answer;
        if (const auto* msg = json->get("message")) {
            answer = trim(msg->getString("content"));
        } else {
            answer = trim(json->getString("response"));
        }
        if (answer.empty()) {
            return std::unexpected("Ollama response contained empty answer");
        }
        return AiResponse{answer, name(), collectCitedNotes(request)};
    }

private:
    core::AiConfig config_;
    std::shared_ptr<HttpClient> http_;
};

// ---------------------------------------------------------------------------
// Local CLI / Custom Script Provider (llama-cli, mlx_lm, custom user scripts)
// ---------------------------------------------------------------------------
class CommandAiProvider final : public AiProvider {
public:
    explicit CommandAiProvider(core::AiConfig cfg) : config_(std::move(cfg)) {}

    std::string name() const override { return "command"; }
    bool isAvailable() const override { return !trim(config_.command).empty(); }

    std::expected<AiResponse, std::string> complete(const AiRequest& request) override {
        if (!isAvailable()) {
            return std::unexpected("command provider requires ai.command to be configured");
        }

#if defined(_WIN32)
        return std::unexpected("command provider is only supported on POSIX systems in this build");
#else
        const bool templateMode =
            config_.command.find("{prompt}") != std::string::npos ||
            config_.command.find("{question}") != std::string::npos ||
            config_.command.find("{context}") != std::string::npos ||
            config_.command.find("{model}") != std::string::npos;

        std::string shellCmd = config_.command;
        auto replaceAll = [](std::string& s, std::string_view from, std::string_view to) {
            std::size_t pos = 0;
            while ((pos = s.find(from, pos)) != std::string::npos) {
                s.replace(pos, from.size(), to);
                pos += to.size();
            }
        };

        // Pass dynamic inputs through environment variables + stdin to prevent shell injection.
        replaceAll(shellCmd, "{prompt}", "\"$TERMI_REX_PROMPT\"");
        replaceAll(shellCmd, "{question}", "\"$TERMI_REX_QUESTION\"");
        replaceAll(shellCmd, "{context}", "\"$TERMI_REX_CONTEXT\"");
        replaceAll(shellCmd, "{model}", "\"$TERMI_REX_MODEL\"");

        const std::string promptStr = formatGroundedUserPrompt(request);
        const std::string contextStr = formatNotesContext(request);
        const std::string modelStr = request.model.empty() ? config_.model : request.model;
        const std::string stdinPayload =
            templateMode ? std::string{} : buildRequestPayloadJson(request).dump();

        int inPipe[2]{-1, -1};
        int outPipe[2]{-1, -1};
        int errPipe[2]{-1, -1};
        if (pipe(inPipe) != 0 || pipe(outPipe) != 0 || pipe(errPipe) != 0) {
            for (int fd : {inPipe[0], inPipe[1], outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
                if (fd >= 0) close(fd);
            }
            return std::unexpected("failed to create pipes for command AI provider");
        }

        const pid_t pid = fork();
        if (pid < 0) {
            for (int fd : {inPipe[0], inPipe[1], outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
                close(fd);
            }
            return std::unexpected("failed to fork command AI provider");
        }

        if (pid == 0) {
            dup2(inPipe[0], STDIN_FILENO);
            dup2(outPipe[1], STDOUT_FILENO);
            dup2(errPipe[1], STDERR_FILENO);

            for (int fd : {inPipe[0], inPipe[1], outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
                close(fd);
            }

            setenv("TERMI_REX_PROMPT", promptStr.c_str(), 1);
            setenv("TERMI_REX_QUESTION", request.question.c_str(), 1);
            setenv("TERMI_REX_CONTEXT", contextStr.c_str(), 1);
            setenv("TERMI_REX_MODEL", modelStr.c_str(), 1);

            execl("/bin/sh", "sh", "-c", shellCmd.c_str(), static_cast<char*>(nullptr));
            _exit(127);
        }

        close(inPipe[0]);
        close(outPipe[1]);
        close(errPipe[1]);

        if (!stdinPayload.empty()) {
            std::size_t written = 0;
            while (written < stdinPayload.size()) {
                const ssize_t n = write(inPipe[1], stdinPayload.data() + written, stdinPayload.size() - written);
                if (n <= 0) break;
                written += static_cast<std::size_t>(n);
            }
        }
        close(inPipe[1]);

        fcntl(outPipe[0], F_SETFL, O_NONBLOCK);
        fcntl(errPipe[0], F_SETFL, O_NONBLOCK);

        std::string stdoutData;
        std::string stderrData;
        bool outOpen = true;
        bool errOpen = true;

        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(config_.timeoutMs);
        bool timedOut = false;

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

            const int waitMs = static_cast<int>(std::min<long long>(remaining.count(), 250));
            const int ready = poll(fds.data(), nfds, waitMs);
            if (ready < 0) continue;

            char buf[4096];
            for (nfds_t i = 0; i < nfds; ++i) {
                if (fds[i].revents & (POLLIN | POLLHUP)) {
                    const ssize_t n = read(fds[i].fd, buf, sizeof(buf));
                    if (n > 0) {
                        if (fds[i].fd == outPipe[0]) {
                            stdoutData.append(buf, static_cast<std::size_t>(n));
                        } else {
                            stderrData.append(buf, static_cast<std::size_t>(n));
                        }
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
            return std::unexpected("command AI provider timed out");
        }

        int status = 0;
        waitpid(pid, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            std::string err = trim(stderrData);
            if (err.empty()) {
                err = "command exited with status " + std::to_string(code);
            }
            return std::unexpected(err);
        }

        const std::string output = trim(stdoutData);
        if (output.empty()) {
            return std::unexpected("command AI provider produced empty output");
        }

        if (auto parsed = JsonValue::parse(output); parsed && parsed->isObject()) {
            if (const auto err = trim(parsed->getString("error")); !err.empty()) {
                return std::unexpected(err);
            }
            if (const auto ans = trim(parsed->getString("answer")); !ans.empty()) {
                return AiResponse{ans, name(), collectCitedNotes(request)};
            }
        }

        return AiResponse{output, name(), collectCitedNotes(request)};
#endif
    }

private:
    core::AiConfig config_;
};

// ---------------------------------------------------------------------------
// Dynamic Shared-Library Plugin Provider (.dylib / .so)
// ---------------------------------------------------------------------------
class DynamicPluginProvider final : public AiProvider {
public:
    explicit DynamicPluginProvider(core::AiConfig cfg) : config_(std::move(cfg)) {
#if !defined(_WIN32)
        if (!config_.pluginPath.empty()) {
            handle_ = dlopen(config_.pluginPath.c_str(), RTLD_NOW | RTLD_LOCAL);
            if (handle_) {
                nameFn_ = reinterpret_cast<TermiRexPluginNameFn>(
                    dlsym(handle_, "termi_rex_ai_provider_name"));
                completeFn_ = reinterpret_cast<TermiRexPluginCompleteFn>(
                    dlsym(handle_, "termi_rex_ai_complete"));
                freeFn_ = reinterpret_cast<TermiRexPluginFreeFn>(
                    dlsym(handle_, "termi_rex_ai_free"));
            } else if (const char* err = dlerror()) {
                loadError_ = err;
            }
        }
#endif
    }

    ~DynamicPluginProvider() override {
#if !defined(_WIN32)
        if (handle_) {
            dlclose(handle_);
            handle_ = nullptr;
        }
#endif
    }

    std::string name() const override {
        if (nameFn_) {
            if (const char* n = nameFn_(); n && *n) return n;
        }
        return "plugin";
    }

    bool isAvailable() const override {
        return handle_ != nullptr && completeFn_ != nullptr;
    }

    std::expected<AiResponse, std::string> complete(const AiRequest& request) override {
        if (!isAvailable()) {
            return std::unexpected(
                loadError_.empty()
                    ? "AI plugin not loaded or missing termi_rex_ai_complete symbol"
                    : "AI plugin load failed: " + loadError_);
        }

        const std::string payload = buildRequestPayloadJson(request).dump();
        std::array<char, 512> errBuf{};
        char* raw = completeFn_(payload.c_str(), errBuf.data(), errBuf.size());
        if (!raw) {
            return std::unexpected(
                errBuf[0] != '\0' ? std::string(errBuf.data()) : "plugin returned null response");
        }

        std::string output(raw);
        if (freeFn_) {
            freeFn_(raw);
        } else {
            std::free(raw);
        }

        output = trim(output);
        if (output.empty()) {
            return std::unexpected("plugin returned empty answer");
        }
        if (auto parsed = JsonValue::parse(output); parsed && parsed->isObject()) {
            if (const auto err = trim(parsed->getString("error")); !err.empty()) {
                return std::unexpected(err);
            }
            if (const auto ans = trim(parsed->getString("answer")); !ans.empty()) {
                return AiResponse{ans, name(), collectCitedNotes(request)};
            }
        }
        return AiResponse{output, name(), collectCitedNotes(request)};
    }

private:
    core::AiConfig config_;
    void* handle_ = nullptr;
    TermiRexPluginNameFn nameFn_ = nullptr;
    TermiRexPluginCompleteFn completeFn_ = nullptr;
    TermiRexPluginFreeFn freeFn_ = nullptr;
    std::string loadError_;
};

}  // namespace

std::string formatNotesContext(const AiRequest& request) {
    if (request.notes.empty()) {
        return "(No saved notes matched.)";
    }

    std::ostringstream oss;
    for (std::size_t i = 0; i < request.notes.size(); ++i) {
        const auto& note = request.notes[i];
        if (i > 0) oss << "\n---\n";
        if (note.id > 0) {
            oss << "[Note #" << note.id << ": " << note.title << "]\n";
        } else {
            oss << "[Active Note: " << note.title << "]\n";
        }
        constexpr std::size_t kMaxNoteChars = 4000;
        if (note.content.size() > kMaxNoteChars) {
            oss << note.content.substr(0, kMaxNoteChars) << "\n...(truncated)";
        } else {
            oss << note.content;
        }
    }
    return oss.str();
}

std::string formatGroundedUserPrompt(const AiRequest& request) {
    std::ostringstream oss;
    oss << "User notes context:\n"
        << formatNotesContext(request)
        << "\n\nQuestion: " << request.question;
    return oss.str();
}

void AiProviderRegistry::registerProvider(std::string name, AiProviderFactory factory) {
    factories_.insert_or_assign(std::move(name), std::move(factory));
}

bool AiProviderRegistry::hasProvider(std::string_view name) const {
    return factories_.find(name) != factories_.end();
}

std::unique_ptr<AiProvider> AiProviderRegistry::create(
    std::string_view name,
    const core::AiConfig& config,
    std::shared_ptr<HttpClient> httpClient) const {
    const auto it = factories_.find(name);
    if (it == factories_.end()) {
        return nullptr;
    }
    return it->second(config, std::move(httpClient));
}

AiProviderRegistry AiProviderRegistry::withBuiltins() {
    AiProviderRegistry reg;
    reg.registerProvider("openai", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient> http) {
        return std::make_unique<OpenAiCompatibleProvider>(cfg, std::move(http));
    });
    reg.registerProvider("openai-compatible", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient> http) {
        return std::make_unique<OpenAiCompatibleProvider>(cfg, std::move(http));
    });
    reg.registerProvider("anthropic", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient> http) {
        return std::make_unique<AnthropicProvider>(cfg, std::move(http));
    });
    reg.registerProvider("gemini", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient> http) {
        return std::make_unique<GeminiProvider>(cfg, std::move(http));
    });
    reg.registerProvider("ollama", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient> http) {
        return std::make_unique<OllamaProvider>(cfg, std::move(http));
    });
    reg.registerProvider("command", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient>) {
        return std::make_unique<CommandAiProvider>(cfg);
    });
    reg.registerProvider("local", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient>) {
        return std::make_unique<CommandAiProvider>(cfg);
    });
    reg.registerProvider("plugin", [](const core::AiConfig& cfg, std::shared_ptr<HttpClient>) {
        return std::make_unique<DynamicPluginProvider>(cfg);
    });
    return reg;
}

std::unique_ptr<AiProvider> createConfiguredProvider(
    const core::AiConfig& config,
    std::shared_ptr<HttpClient> httpClient,
    const AiProviderRegistry& registry) {
    if (!config.enabled || config.provider.empty() || config.provider == "none") {
        return nullptr;
    }
    return registry.create(config.provider, config, std::move(httpClient));
}

}  // namespace termi_rex::ai
