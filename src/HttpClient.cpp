#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>

#include "HttpClient.h"

#include <cstdio>
#include <sstream>
#include <vector>

namespace tb {

namespace {

std::wstring Widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
    return out;
}

std::string LastErrorText(DWORD code, const char* stage) {
    std::ostringstream oss;
    oss << stage << " failed (Win32 error " << code << ")";
    switch (code) {
        case ERROR_WINHTTP_TIMEOUT: oss << ": timeout"; break;
        case ERROR_WINHTTP_CANNOT_CONNECT: oss << ": cannot connect"; break;
        case ERROR_WINHTTP_NAME_NOT_RESOLVED: oss << ": DNS failed"; break;
        case ERROR_WINHTTP_SECURE_FAILURE: oss << ": TLS/SSL failure"; break;
        case ERROR_WINHTTP_INVALID_SERVER_RESPONSE: oss << ": invalid server response"; break;
        default: break;
    }
    return oss.str();
}

} // namespace

HttpResponse HttpPostJson(const std::string& url,
                          const std::string& bearerToken,
                          const std::string& body,
                          int timeoutMs) {
    HttpResponse result;

    // ---------- 1. 解析 URL（只支持 http/https） ----------
    bool secure = false;
    size_t schemeEnd = std::string::npos;
    if (url.compare(0, 8, "https://") == 0) {
        secure = true;
        schemeEnd = 8;
    } else if (url.compare(0, 7, "http://") == 0) {
        schemeEnd = 7;
    } else {
        result.error = "unsupported URL (need http/https): " + url;
        return result;
    }

    size_t pathPos = url.find('/', schemeEnd);
    std::string hostPort = url.substr(schemeEnd, pathPos == std::string::npos ? std::string::npos : pathPos - schemeEnd);
    std::string path = (pathPos == std::string::npos) ? "/" : url.substr(pathPos);

    std::string host = hostPort;
    int port = secure ? 443 : 80;
    size_t colon = hostPort.rfind(':');
    if (colon != std::string::npos) {
        host = hostPort.substr(0, colon);
        int parsed = std::atoi(hostPort.substr(colon + 1).c_str());
        if (parsed > 0 && parsed < 65536) port = parsed;
    }

    std::wstring wHost = Widen(host);
    std::wstring wPath = Widen(path);
    std::wstring wToken = Widen(bearerToken);
    if (wHost.empty() || wPath.empty()) {
        result.error = "bad URL: " + url;
        return result;
    }

    // ---------- 2. 建立会话 ----------
    HINTERNET hSession = WinHttpOpen(L"TankBattle/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS,
                                     0);
    if (!hSession) {
        result.error = LastErrorText(GetLastError(), "WinHttpOpen");
        return result;
    }

    WinHttpSetTimeouts(hSession, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(),
                                        static_cast<INTERNET_PORT>(port), 0);
    if (!hConnect) {
        result.error = LastErrorText(GetLastError(), "WinHttpConnect");
        WinHttpCloseHandle(hSession);
        return result;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", wPath.c_str(),
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            secure ? WINHTTP_FLAG_SECURE : 0);
    if (!hRequest) {
        result.error = LastErrorText(GetLastError(), "WinHttpOpenRequest");
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return result;
    }

#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
    if (secure) {
        DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        WinHttpSetOption(hRequest, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
    }
#endif

    // ---------- 3. 发送请求 ----------
    std::wstring headers = L"Content-Type: application/json\r\nAccept: application/json\r\nAuthorization: Bearer " + wToken + L"\r\n";

    BOOL ok = WinHttpSendRequest(hRequest,
                                 headers.c_str(), static_cast<DWORD>(headers.size()),
                                 static_cast<LPVOID>(const_cast<char*>(body.data())),
                                 static_cast<DWORD>(body.size()),
                                 static_cast<DWORD>(body.size()),
                                 0);
    if (!ok) {
        result.error = LastErrorText(GetLastError(), "WinHttpSendRequest");
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return result;
    }

    ok = WinHttpReceiveResponse(hRequest, nullptr);
    if (!ok) {
        result.error = LastErrorText(GetLastError(), "WinHttpReceiveResponse");
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return result;
    }

    // ---------- 4. 读取状态码和响应体 ----------
    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX,
                        &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
    result.status = static_cast<int>(statusCode);

    std::string responseBody;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &available)) {
            result.error = LastErrorText(GetLastError(), "WinHttpQueryDataAvailable");
            break;
        }
        if (available == 0) break;

        std::vector<char> chunk(available);
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, chunk.data(), available, &read)) {
            result.error = LastErrorText(GetLastError(), "WinHttpReadData");
            break;
        }
        if (read == 0) break;
        responseBody.append(chunk.data(), read);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    result.body = std::move(responseBody);
    result.transportOk = result.error.empty();
    return result;
}

} // namespace tb