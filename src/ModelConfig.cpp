#include "ModelConfig.h"
#include "JsonUtil.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>

namespace tb {

namespace {

std::string Trim(std::string s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\r' || s.front() == '\n' || s.front() == '\t')) {
        s.erase(s.begin());
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n' || s.back() == '\t')) {
        s.pop_back();
    }
    return s;
}

std::string NormalizeEndpoint(std::string url) {
    url = Trim(url);
    while (!url.empty() && url.back() == '/') url.pop_back();
    if (url.empty()) return url;

    const std::string suffix = "/chat/completions";
    if (url.size() >= suffix.size() &&
        url.compare(url.size() - suffix.size(), suffix.size(), suffix) == 0) {
        return url;
    }

    // 只有域名，或者以 /v1 结尾的 base_url：自动补全 /chat/completions
    size_t schemeEnd = url.find("://");
    size_t firstSlashAfterHost = (schemeEnd == std::string::npos)
                                     ? std::string::npos
                                     : url.find('/', schemeEnd + 3);
    bool hasPath = firstSlashAfterHost != std::string::npos;
    bool endsWithV1 = url.size() >= 3 && url.compare(url.size() - 3, 3, "/v1") == 0;
    if (!hasPath || endsWithV1) {
        return url + suffix;
    }
    return url;   // 其他情况视为完整 URL
}

} // namespace

ModelConfig ModelConfig::Load(const std::string& path) {
    ModelConfig c;
    c.sourcePath = path;

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        c.error = "config file not found: " + path;
        return c;
    }

    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    c.loaded = true;

    ExtractStringField(text, "provider", c.provider);
    ExtractStringField(text, "base_url", c.baseUrl);
    ExtractStringField(text, "model", c.model);
    ExtractStringField(text, "api_key", c.apiKey);
    ExtractStringField(text, "api_key_env", c.apiKeyEnv);
    ExtractIntField(text, "timeout_ms", c.timeoutMs);
    ExtractIntField(text, "action_ms", c.actionMs);
    ExtractIntField(text, "request_delay_ms", c.requestDelayMs);
    ExtractIntField(text, "max_tokens", c.maxTokens);
    ExtractNumberField(text, "temperature", c.temperature);
    ExtractBoolField(text, "json_mode", c.jsonMode);
    ExtractBoolField(text, "disable_thinking", c.disableThinking);

    c.baseUrl = NormalizeEndpoint(c.baseUrl);

    if (c.provider.empty()) c.provider = "Model";
    if (c.model.empty()) c.model = "deepseek-flash";
    if (c.apiKeyEnv.empty()) c.apiKeyEnv = "DEEPSEEK_API_KEY";

    // 环境变量优先，方便不把 key 写进文件
    const char* envKey = std::getenv(c.apiKeyEnv.c_str());
    if (envKey && *envKey) {
        c.apiKey = envKey;
    }

    if (c.apiKey.empty()) {
        c.error = "api_key empty (set it in model.json or env " + c.apiKeyEnv + ")";
    } else if (c.timeoutMs < 1000) {
        c.timeoutMs = 1000;
    } else if (c.timeoutMs > 60000) {
        c.timeoutMs = 60000;
    }

    if (c.actionMs < 150) c.actionMs = 150;
    if (c.actionMs > 3000) c.actionMs = 3000;
    if (c.requestDelayMs < 0) c.requestDelayMs = 0;
    if (c.requestDelayMs > c.actionMs) c.requestDelayMs = c.actionMs;
    if (c.maxTokens < 64) c.maxTokens = 64;
    if (c.maxTokens > 2000) c.maxTokens = 2000;
    if (c.temperature < 0.0) c.temperature = 0.0;
    if (c.temperature > 2.0) c.temperature = 2.0;

    return c;
}

} // namespace tb