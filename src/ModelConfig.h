#pragma once

#include <string>

namespace tb {

// 大模型接入配置（OpenAI 兼容的 /chat/completions 接口）
struct ModelConfig {
    std::string provider = "DeepSeek";   // 只用于 HUD / 日志显示
    std::string baseUrl = "https://api.deepseek.com/chat/completions";
    std::string model = "deepseek-flash";
    std::string apiKey;
    std::string apiKeyEnv = "DEEPSEEK_API_KEY";

    int timeoutMs = 8000;        // 单次 HTTP 超时
    int actionMs = 450;          // 一条模型指令的执行时长
    int requestDelayMs = 120;    // 指令开始执行后多久抓取下一张快照
    int maxTokens = 200;
    double temperature = 0.2;

    bool jsonMode = true;          // 发送 response_format={"type":"json_object"}
    bool disableThinking = true;   // DeepSeek: thinking={"type":"disabled"}

    bool loaded = false;
    std::string sourcePath;
    std::string error;             // 配置不可用时的原因

    bool IsUsable() const { return loaded && error.empty() && !apiKey.empty(); }

    // 读取 config/model.json；环境变量（api_key_env）优先于文件里的 api_key
    static ModelConfig Load(const std::string& path);
};

} // namespace tb