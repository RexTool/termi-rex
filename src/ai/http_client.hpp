#pragma once

#include <expected>
#include <map>
#include <memory>
#include <string>

namespace termi_rex::ai {

struct HttpRequest {
    std::string url;
    std::map<std::string, std::string> headers;
    std::string body;
    int timeoutMs = 30000;
};

struct HttpResponse {
    long statusCode = 0;
    std::string body;
};

class HttpClient {
public:
    virtual ~HttpClient() = default;
    [[nodiscard]] virtual std::expected<HttpResponse, std::string> postJson(
        const HttpRequest& request) = 0;
};

[[nodiscard]] std::shared_ptr<HttpClient> createDefaultHttpClient();

}  // namespace termi_rex::ai
