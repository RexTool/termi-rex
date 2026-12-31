#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

extern "C" {

const char* termi_rex_ai_provider_name() {
    return "sample-plugin";
}

char* termi_rex_ai_complete(const char* requestJson, char* errBuf, std::size_t errBufSize) {
    if (!requestJson) {
        if (errBuf && errBufSize > 0) {
            std::snprintf(errBuf, errBufSize, "null request json");
        }
        return nullptr;
    }

    // Minimal standalone JSON field extraction for demonstration purposes.
    const std::string payload(requestJson);
    const std::string key = "\"question\":\"";
    std::string question;
    if (const auto pos = payload.find(key); pos != std::string::npos) {
        const auto start = pos + key.size();
        const auto end = payload.find('"', start);
        if (end != std::string::npos) {
            question = payload.substr(start, end - start);
        }
    }

    const std::string answer = "Plugin echoed: " + question;
    char* out = static_cast<char*>(std::malloc(answer.size() + 1));
    std::memcpy(out, answer.c_str(), answer.size() + 1);
    return out;
}

void termi_rex_ai_free(char* ptr) {
    std::free(ptr);
}

}  // extern "C"
