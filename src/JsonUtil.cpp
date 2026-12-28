#include "JsonUtil.h"

#include <cctype>
#include <cstdlib>
#include <cstdio>

namespace tb {

namespace {

void AppendUtf8(std::string& out, unsigned int cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

bool ParseHex4(const std::string& s, size_t pos, unsigned int& out) {
    if (pos + 4 > s.size()) return false;
    unsigned int v = 0;
    for (size_t i = 0; i < 4; ++i) {
        char c = s[pos + i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= static_cast<unsigned int>(c - '0');
        else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned int>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned int>(c - 'A' + 10);
        else return false;
    }
    out = v;
    return true;
}

size_t SkipWs(const std::string& s, size_t pos) {
    while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
    return pos;
}

// 在 json 中定位 `"key"` 后面的冒号位置；失败返回 npos
size_t FindValuePos(const std::string& json, const std::string& key) {
    const std::string pattern = "\"" + key + "\"";
    size_t searchFrom = 0;
    while (true) {
        size_t k = json.find(pattern, searchFrom);
        if (k == std::string::npos) return std::string::npos;

        size_t p = SkipWs(json, k + pattern.size());
        if (p < json.size() && json[p] == ':') {
            return SkipWs(json, p + 1);
        }
        searchFrom = k + pattern.size();
    }
}

// 从 pos（指向开引号）解析 JSON 字符串
bool ParseJsonStringAt(const std::string& json, size_t pos, std::string& out) {
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '"') return true;
        if (c != '\\') {
            out.push_back(c);
            continue;
        }
        if (pos >= json.size()) return false;
        char e = json[pos++];
        switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned int cp = 0;
                if (!ParseHex4(json, pos, cp)) return false;
                pos += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= json.size() &&
                    json[pos] == '\\' && json[pos + 1] == 'u') {
                    unsigned int low = 0;
                    if (ParseHex4(json, pos + 2, low) && low >= 0xDC00 && low <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        pos += 6;
                    }
                }
                AppendUtf8(out, cp);
                break;
            }
            default:
                out.push_back(e);
                break;
        }
    }
    return false;
}

} // namespace

std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

bool ExtractStringField(const std::string& json, const std::string& key, std::string& out) {
    size_t p = FindValuePos(json, key);
    if (p == std::string::npos) return false;
    return ParseJsonStringAt(json, p, out);
}

bool ExtractBoolField(const std::string& json, const std::string& key, bool& out) {
    size_t p = FindValuePos(json, key);
    if (p == std::string::npos) return false;

    if (json.compare(p, 4, "true") == 0) { out = true; return true; }
    if (json.compare(p, 5, "false") == 0) { out = false; return true; }

    // 兼容模型偶尔输出 "shoot": "true" 的情况
    if (json[p] == '"') {
        std::string s;
        if (!ParseJsonStringAt(json, p, s)) return false;
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (s == "true" || s == "yes" || s == "1") { out = true; return true; }
        if (s == "false" || s == "no" || s == "0") { out = false; return true; }
    }
    return false;
}

bool ExtractIntField(const std::string& json, const std::string& key, int& out) {
    size_t p = FindValuePos(json, key);
    if (p == std::string::npos) return false;
    char* end = nullptr;
    long v = std::strtol(json.c_str() + p, &end, 10);
    if (end == json.c_str() + p) return false;
    out = static_cast<int>(v);
    return true;
}

bool ExtractNumberField(const std::string& json, const std::string& key, double& out) {
    size_t p = FindValuePos(json, key);
    if (p == std::string::npos) return false;
    char* end = nullptr;
    double v = std::strtod(json.c_str() + p, &end);
    if (end == json.c_str() + p) return false;
    out = v;
    return true;
}

} // namespace tb