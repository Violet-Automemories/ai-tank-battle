#pragma once

#include <string>

namespace tb {

struct HttpResponse {
    bool transportOk = false;   // 是否成功完成一次 HTTP 往返（不代表 200）
    int status = 0;             // HTTP 状态码
    std::string body;
    std::string error;          // 传输层错误描述
};

// 使用 Windows 自带的 WinHTTP 发送 HTTPS POST（JSON），不依赖 libcurl
HttpResponse HttpPostJson(const std::string& url,
                          const std::string& bearerToken,
                          const std::string& body,
                          int timeoutMs);

} // namespace tb