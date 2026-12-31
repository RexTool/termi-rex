#include "ai/http_client.hpp"

#ifdef TERMI_REX_HAS_CURL
#include <curl/curl.h>
#include <mutex>
#endif

namespace termi_rex::ai {

namespace {

#ifdef TERMI_REX_HAS_CURL
std::size_t writeCallback(char* ptr, std::size_t size, std::size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    const std::size_t total = size * nmemb;
    out->append(ptr, total);
    return total;
}

class CurlHttpClient final : public HttpClient {
public:
    CurlHttpClient() {
        static std::once_flag initFlag;
        std::call_once(initFlag, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });
    }

    std::expected<HttpResponse, std::string> postJson(const HttpRequest& request) override {
        CURL* curl = curl_easy_init();
        if (!curl) {
            return std::unexpected("failed to initialize libcurl handle");
        }

        HttpResponse response;
        curl_slist* headerList = nullptr;
        headerList = curl_slist_append(headerList, "Content-Type: application/json");
        for (const auto& [key, val] : request.headers) {
            const std::string line = key + ": " + val;
            headerList = curl_slist_append(headerList, line.c_str());
        }

        char errBuf[CURL_ERROR_SIZE] = {0};
        curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerList);
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(request.body.size()));
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(request.timeoutMs));
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 10000L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &writeCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
        curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errBuf);

        const CURLcode res = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.statusCode);

        curl_slist_free_all(headerList);
        curl_easy_cleanup(curl);

        if (res != CURLE_OK) {
            const std::string msg = errBuf[0] != '\0' ? errBuf : curl_easy_strerror(res);
            return std::unexpected("HTTP request failed: " + msg);
        }
        return response;
    }
};
#else
class UnavailableHttpClient final : public HttpClient {
public:
    std::expected<HttpResponse, std::string> postJson(const HttpRequest&) override {
        return std::unexpected("HTTP client unavailable (built without libcurl)");
    }
};
#endif

}  // namespace

std::shared_ptr<HttpClient> createDefaultHttpClient() {
#ifdef TERMI_REX_HAS_CURL
    return std::make_shared<CurlHttpClient>();
#else
    return std::make_shared<UnavailableHttpClient>();
#endif
}

}  // namespace termi_rex::ai
