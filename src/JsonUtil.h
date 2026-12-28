#pragma once

#include <string>

namespace tb {

// ---------- 轻量 JSON 工具（不引入第三方库） ----------

// 转义为 JSON 字符串内容（不带两侧引号）
std::string JsonEscape(const std::string& s);

// 从 JSON 文本中读取 `"key": "value"` 字符串字段，支持常见转义与 \uXXXX
bool ExtractStringField(const std::string& json, const std::string& key, std::string& out);

// 读取布尔字段，兼容 true / false 以及 "true" / "false" 字符串
bool ExtractBoolField(const std::string& json, const std::string& key, bool& out);

// 读取整数字段
bool ExtractIntField(const std::string& json, const std::string& key, int& out);

// 读取数字字段（浮点）
bool ExtractNumberField(const std::string& json, const std::string& key, double& out);

} // namespace tb
