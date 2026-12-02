// td-cpp —— tie:data 明文数据格式的 C++ 读写库
// Copyright (C) 2026 houyangbaoxin2009
// 本作品按 TPL-2.3 发布，完整条款见仓根 LICENSE。
#include "td/td.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <system_error>

namespace td {
namespace {

void AppendUtf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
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

bool ValidUtf8(const std::string& text) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
    std::size_t i = 0;
    while (i < text.size()) {
        unsigned char c = bytes[i];
        if (c < 0x80) { ++i; continue; }
        int length = 0;
        std::uint32_t cp = 0;
        if ((c & 0xE0) == 0xC0) { length = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { length = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { length = 4; cp = c & 0x07; }
        else return false;
        if (i + static_cast<std::size_t>(length) > text.size()) return false;
        for (int j = 1; j < length; ++j) {
            unsigned char next = bytes[i + static_cast<std::size_t>(j)];
            if ((next & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (next & 0x3F);
        }
        if ((length == 2 && cp < 0x80) || (length == 3 && cp < 0x800) || (length == 4 && cp < 0x10000)) return false;
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
        i += static_cast<std::size_t>(length);
    }
    return true;
}

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

const std::vector<std::string> kNumberSuffixes = {
    "i128", "u128", "i16", "i32", "i64", "i8", "u16", "u32", "u64", "u8", "f32", "f64"
};

std::string Quote(const std::string& value) {
    std::string out = "\"";
    for (unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        case '\0': out += "\\0"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (c < 0x20) {
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04X", static_cast<unsigned>(c));
                out += buffer;
            } else out.push_back(static_cast<char>(c));
        }
    }
    out.push_back('"');
    return out;
}

std::string NumberText(const Value& value, const Options& options) {
    if (options.preserve_raw && !value.text.empty()) return value.text;
    if (value.type == Type::Int) return std::to_string(value.integer);
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), value.floating, std::chars_format::general, 17);
    if (result.ec != std::errc()) throw std::runtime_error("浮点数写出失败");
    return std::string(buffer, result.ptr);
}

void WriteValue(const Value& value, const Options& options, int depth, std::string& out) {
    if (value.type == Type::Array || value.type == Type::Table) {
        std::size_t count = value.size();
        if (count == 0) { out += "[]"; return; }
        out.push_back('[');
        if (options.pretty) {
            out.push_back('\n');
            if (value.type == Type::Table) {
                std::vector<const Entry*> entries;
                entries.reserve(count);
                for (const auto& entry : value.table) entries.push_back(&entry);
                if (!options.insertion_order)
                    std::sort(entries.begin(), entries.end(), [](const Entry* a, const Entry* b) { return a->first < b->first; });
                for (std::size_t i = 0; i < entries.size(); ++i) {
                    for (int d = 0; d <= depth; ++d) out += options.indent;
                    out += Quote(entries[i]->first) + ": ";
                    WriteValue(entries[i]->second, options, depth + 1, out);
                    if (options.trailing_comma || i + 1 < entries.size()) out.push_back(',');
                    out.push_back('\n');
                }
            } else {
                for (std::size_t i = 0; i < count; ++i) {
                    for (int d = 0; d <= depth; ++d) out += options.indent;
                    WriteValue(value.array[i], options, depth + 1, out);
                    if (options.trailing_comma || i + 1 < count) out.push_back(',');
                    out.push_back('\n');
                }
            }
            for (int d = 0; d < depth; ++d) out += options.indent;
        } else {
            if (value.type == Type::Table) {
                std::vector<const Entry*> entries;
                entries.reserve(count);
                for (const auto& entry : value.table) entries.push_back(&entry);
                if (!options.insertion_order)
                    std::sort(entries.begin(), entries.end(), [](const Entry* a, const Entry* b) { return a->first < b->first; });
                for (std::size_t i = 0; i < entries.size(); ++i) {
                    if (i) out += ", ";
                    out += Quote(entries[i]->first) + ": ";
                    WriteValue(entries[i]->second, options, depth + 1, out);
                }
            } else {
                for (std::size_t i = 0; i < count; ++i) {
                    if (i) out += ", ";
                    WriteValue(value.array[i], options, depth + 1, out);
                }
            }
        }
        out.push_back(']');
        return;
    }
    switch (value.type) {
    case Type::Bool: out += value.boolean ? "true" : "false"; break;
    case Type::String: out += Quote(value.text); break;
    case Type::Int: case Type::Float: out += NumberText(value, options); break;
    default: throw std::logic_error("未知的值类型");
    }
}

class Parser {
public:
    explicit Parser(const std::string& source) : source_(source) {}

    Value Parse() {
        if (source_.size() >= 3 && static_cast<unsigned char>(source_[0]) == 0xEF &&
            static_cast<unsigned char>(source_[1]) == 0xBB && static_cast<unsigned char>(source_[2]) == 0xBF)
            pos_ = 3;
        Skip();
        if (StartsWith("type")) ParseHeader();
        Skip();
        SkipOptionalName();
        Skip();
        Value root = ParseValue();
        Skip();
        if (pos_ != source_.size()) Fail("根值后有额外内容");
        return root;
    }

private:
    const std::string& source_;
    std::size_t pos_ = 0;
    std::size_t line_ = 1;
    std::size_t column_ = 1;

    [[noreturn]] void Fail(const std::string& message) const {
        throw Error(message, line_, column_, pos_);
    }
    bool StartsWith(const char* word) const {
        std::size_t n = 0;
        while (word[n]) ++n;
        if (pos_ + n > source_.size()) return false;
        for (std::size_t i = 0; i < n; ++i) if (source_[pos_ + i] != word[i]) return false;
        return true;
    }
    void Advance(std::size_t count = 1) {
        for (std::size_t i = 0; i < count && pos_ < source_.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(source_[pos_++]);
            if (c == '\n') { ++line_; column_ = 1; }
            else if ((c & 0xC0) != 0x80) ++column_;
        }
    }
    void Skip() {
        while (pos_ < source_.size()) {
            char c = source_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { Advance(); continue; }
            if (c == '/' && pos_ + 1 < source_.size() && source_[pos_ + 1] == '/') {
                while (pos_ < source_.size() && source_[pos_] != '\n') Advance();
                continue;
            }
            break;
        }
    }
    void ParseHeader() {
        std::size_t end = source_.find('\n', pos_);
        if (end == std::string::npos) end = source_.size();
        std::string line = source_.substr(pos_, end - pos_);
        std::string compact;
        for (char c : line) if (c != ' ' && c != '\t' && c != '\r') compact.push_back(c);
        if (compact != "typetie<data>") Fail("tie:data 只允许 type tie<data> 文件头");
        Advance(end - pos_);
    }
    void SkipOptionalName() {
        std::size_t start = pos_, savedLine = line_, savedColumn = column_;
        while (pos_ < source_.size()) {
            char c = source_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { Advance(); continue; }
            break;
        }
        std::size_t name = pos_;
        while (pos_ < source_.size()) {
            char c = source_[pos_];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
                (pos_ > name && c >= '0' && c <= '9')) { Advance(); continue; }
            break;
        }
        if (pos_ == name) { pos_ = start; line_ = savedLine; column_ = savedColumn; return; }
        Skip();
        if (pos_ >= source_.size() || source_[pos_] != '=') { pos_ = start; line_ = savedLine; column_ = savedColumn; return; }
        Advance();
        Skip();
        if (pos_ >= source_.size() || source_[pos_] != '[') Fail("可选表名后必须是表字面量");
    }
    std::uint32_t Hex4() {
        std::uint32_t cp = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos_ >= source_.size()) Fail("\\u 转义不完整");
            int digit = HexDigit(source_[pos_]);
            if (digit < 0) Fail("\\u 转义含非十六进制字符");
            cp = (cp << 4) | static_cast<std::uint32_t>(digit);
            Advance();
        }
        return cp;
    }
    std::string ParseString() {
        if (pos_ >= source_.size() || source_[pos_] != '"') Fail("期望字符串");
        Advance();
        std::string out;
        while (true) {
            if (pos_ >= source_.size()) Fail("字符串未闭合");
            unsigned char c = static_cast<unsigned char>(source_[pos_]);
            if (c == '"') { Advance(); break; }
            if (c < 0x20) Fail("字符串含未转义的控制字符");
            if (c != '\\') { out.push_back(static_cast<char>(c)); Advance(); continue; }
            Advance();
            if (pos_ >= source_.size()) Fail("转义未闭合");
            char escape = source_[pos_];
            Advance();
            switch (escape) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case 'n': out.push_back('\n'); break;
            case 't': out.push_back('\t'); break;
            case 'r': out.push_back('\r'); break;
            case '0': out.push_back('\0'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'u': {
                std::uint32_t cp = Hex4();
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (pos_ + 1 >= source_.size() || source_[pos_] != '\\' || source_[pos_ + 1] != 'u')
                        Fail("高位代理项后必须紧跟低位代理项");
                    Advance(2);
                    std::uint32_t low = Hex4();
                    if (low < 0xDC00 || low > 0xDFFF) Fail("低位代理项无效");
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) Fail("孤立低位代理项");
                AppendUtf8(out, cp);
                break;
            }
            default: Fail("未知转义");
            }
        }
        if (!ValidUtf8(out)) Fail("字符串不是合法 UTF-8");
        return out;
    }
    Value ParseChar() {
        std::size_t begin = pos_;
        Advance();
        std::uint32_t cp = 0;
        if (pos_ >= source_.size()) Fail("字符字面量未闭合");
        if (source_[pos_] == '\\') {
            Advance();
            if (pos_ >= source_.size()) Fail("字符转义未闭合");
            char escape = source_[pos_];
            Advance();
            switch (escape) {
            case 'n': cp = '\n'; break;
            case 't': cp = '\t'; break;
            case 'r': cp = '\r'; break;
            case '0': cp = 0; break;
            case '\\': cp = '\\'; break;
            case '\'': cp = '\''; break;
            default: Fail("未知字符转义");
            }
        } else {
            unsigned char c = static_cast<unsigned char>(source_[pos_]);
            Advance();
            cp = c;
            if (c >= 0x80) {
                std::size_t extra = c < 0xE0 ? 1 : (c < 0xF0 ? 2 : 3);
                cp &= c < 0xE0 ? 0x1F : (c < 0xF0 ? 0x0F : 0x07);
                for (std::size_t i = 0; i < extra; ++i) {
                    if (pos_ >= source_.size() || (static_cast<unsigned char>(source_[pos_]) & 0xC0) != 0x80) Fail("非法 UTF-8 字符");
                    cp = (cp << 6) | (static_cast<unsigned char>(source_[pos_]) & 0x3F);
                    Advance();
                }
            }
        }
        if (pos_ >= source_.size() || source_[pos_] != '\'') Fail("字符字面量未闭合");
        Advance();
        return Value::Int(static_cast<std::int64_t>(cp), source_.substr(begin, pos_ - begin));
    }
    Value ParseNumber() {
        std::size_t begin = pos_;
        while (pos_ < source_.size()) {
            char c = source_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',' || c == ']' || c == '}' || c == ':' || c == '/') break;
            Advance();
        }
        if (pos_ == begin) Fail("期望值");
        std::string token = source_.substr(begin, pos_ - begin);
        if (token == "true") return Value::Bool(true);
        if (token == "false") return Value::Bool(false);
        if (token == "zero") return Value::Int(0, token);
        std::string suffix;
        std::string body = token;
        for (const auto& candidate : kNumberSuffixes) {
            if (token.size() > candidate.size() &&
                token.compare(token.size() - candidate.size(), candidate.size(), candidate) == 0) {
                suffix = candidate;
                body = token.substr(0, token.size() - candidate.size());
                break;
            }
        }
        bool isFloat = suffix == "f32" || suffix == "f64" ||
            body.find('.') != std::string::npos || body.find('e') != std::string::npos || body.find('E') != std::string::npos;
        if (body.empty()) Fail("数值字面量缺少数字");
        if (isFloat) {
            double value = 0;
            auto result = std::from_chars(body.data(), body.data() + body.size(), value, std::chars_format::general);
            if (result.ec != std::errc() || result.ptr != body.data() + body.size() || !std::isfinite(value)) Fail("非法浮点数");
            return Value::Float(value, token);
        }
        std::int64_t value = 0;
        const char* first = body.data();
        const char* last = body.data() + body.size();
        bool negative = first < last && *first == '-';
        if (negative || (first < last && *first == '+')) ++first;
        int base = 10;
        if (last - first > 2 && first[0] == '0' && (first[1] == 'x' || first[1] == 'X')) { base = 16; first += 2; }
        auto result = std::from_chars(first, last, value, base);
        if (result.ec != std::errc() || result.ptr != last) Fail("非法整数");
        if (negative) value = -value;
        return Value::Int(value, token);
    }
    bool LooksLikeTable() {
        std::size_t saved = pos_, savedLine = line_, savedColumn = column_;
        Skip();
        bool table = false;
        if (pos_ < source_.size() && source_[pos_] == '"') {
            ParseString();
            Skip();
            if (pos_ < source_.size() && source_[pos_] == ':') table = true;
        }
        pos_ = saved; line_ = savedLine; column_ = savedColumn;
        return table;
    }
    Value ParseValue() {
        Skip();
        if (pos_ >= source_.size()) Fail("期望值");
        if (source_[pos_] == '[') {
            Advance();
            return LooksLikeTable() ? ParseTableBody() : ParseArrayBody();
        }
        if (source_[pos_] == '"') return Value::String(ParseString());
        if (source_[pos_] == '\'') return ParseChar();
        return ParseNumber();
    }
    Value ParseTableBody() {
        std::vector<Entry> entries;
        while (true) {
            Skip();
            if (pos_ >= source_.size()) Fail("表未闭合");
            if (source_[pos_] == ']') { Advance(); return Value::Table(std::move(entries)); }
            if (source_[pos_] == ',') { Advance(); continue; }
            if (source_[pos_] != '"') Fail("表条目必须以 \"key\": 形式开始");
            std::string key = ParseString();
            Skip();
            if (pos_ >= source_.size() || source_[pos_] != ':') Fail("键 \"" + key + "\" 后缺少冒号");
            Advance();
            Value value = ParseValue();
            for (const auto& entry : entries)
                if (entry.first == key) Fail("重复键 \"" + key + "\"");
            entries.emplace_back(std::move(key), std::move(value));
            Skip();
            if (pos_ < source_.size() && source_[pos_] == ',') { Advance(); continue; }
            if (pos_ >= source_.size() || source_[pos_] != ']') Fail("条目后期望 , 或 ]");
        }
    }
    Value ParseArrayBody() {
        std::vector<Value> items;
        while (true) {
            Skip();
            if (pos_ >= source_.size()) Fail("数组未闭合");
            if (source_[pos_] == ']') { Advance(); return Value::Array(std::move(items)); }
            if (source_[pos_] == ',') { Advance(); continue; }
            items.push_back(ParseValue());
            Skip();
            if (pos_ < source_.size() && source_[pos_] == ',') { Advance(); continue; }
            if (pos_ >= source_.size() || source_[pos_] != ']') Fail("元素后期望 , 或 ]");
        }
    }
};

bool Same(const Value& a, const Value& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
    case Type::Bool: return a.boolean == b.boolean;
    case Type::Int: return a.integer == b.integer;
    case Type::Float: return a.floating == b.floating;
    case Type::String: return a.text == b.text;
    case Type::Array:
        if (a.array.size() != b.array.size()) return false;
        for (std::size_t i = 0; i < a.array.size(); ++i) if (!Same(a.array[i], b.array[i])) return false;
        return true;
    case Type::Table: {
        if (a.table.size() != b.table.size()) return false;
        for (const auto& entry : a.table) {
            const Value* other = b.get(entry.first);
            if (!other || !Same(entry.second, *other)) return false;
        }
        return true;
    }
    }
    return false;
}

std::vector<std::string> PathTokens(const std::string& path) {
    std::vector<std::string> tokens;
    std::size_t i = 0;
    while (i < path.size()) {
        if (path[i] == '.') { ++i; continue; }
        if (path[i] == '[') {
            std::size_t close = path.find(']', i + 1);
            if (close == std::string::npos || path.substr(i + 1, close - i - 1).empty()) throw Error("路径方括号未闭合", 0, 0, i);
            for (std::size_t j = i + 1; j < close; ++j)
                if (path[j] < '0' || path[j] > '9') throw Error("数组下标必须是数字", 0, 0, i);
            tokens.push_back(path.substr(i, close - i + 1));
            i = close + 1;
            continue;
        }
        std::size_t begin = i;
        while (i < path.size() && path[i] != '.' && path[i] != '[') ++i;
        if (i == begin) throw Error("路径含空段", 0, 0, i);
        tokens.push_back(path.substr(begin, i - begin));
    }
    return tokens;
}

std::string JoinPath(const std::string& prefix, const std::string& segment) {
    if (prefix.empty()) return segment;
    if (!segment.empty() && segment[0] == '[') return prefix + segment;
    return prefix + "." + segment;
}

std::string TypeName(Type type) {
    switch (type) {
    case Type::Bool: return "布尔";
    case Type::Int: return "整数";
    case Type::Float: return "浮点";
    case Type::String: return "字符串";
    case Type::Array: return "数组";
    case Type::Table: return "表";
    }
    return "未知";
}

void ValidateNode(const Value& node, const std::vector<SchemaField>& schema, const std::string& prefix, std::vector<Issue>& issues) {
    if (!node.is_table()) {
        issues.push_back({prefix, "节点必须是表，实际为" + TypeName(node.type)});
        return;
    }
    for (const auto& field : schema) {
        std::string path = JoinPath(prefix, field.key);
        const Value* value = node.get(field.key);
        if (!value) {
            if (field.required) issues.push_back({path, "缺少必填字段"});
            continue;
        }
        if (value->type != field.type) {
            issues.push_back({path, "类型应为" + TypeName(field.type) + "，实际为" + TypeName(value->type)});
            continue;
        }
        double number = value->type == Type::Int ? static_cast<double>(value->integer) : value->floating;
        if ((value->type == Type::Int || value->type == Type::Float)) {
            if (field.has_min && number < field.minimum) issues.push_back({path, "小于最小值"});
            if (field.has_max && number > field.maximum) issues.push_back({path, "大于最大值"});
        }
        if (!field.choices.empty() && value->type == Type::String &&
            std::find(field.choices.begin(), field.choices.end(), value->text) == field.choices.end())
            issues.push_back({path, "取值不在允许的集合中"});
        if (field.type == Type::Table) ValidateNode(*value, field.fields, path, issues);
    }
    for (const auto& entry : node.table) {
        auto known = std::find_if(schema.begin(), schema.end(), [&](const SchemaField& field) { return field.key == entry.first; });
        if (known == schema.end()) issues.push_back({JoinPath(prefix, entry.first), "未声明的字段"});
    }
}

Value MergeNode(const Value& base, const Value& patch, Conflict policy, const std::string& path) {
    if (base.is_table() && patch.is_table()) {
        Value result = base;
        for (const auto& entry : patch.table) {
            std::string childPath = JoinPath(path, entry.first);
            const Value* existing = result.get(entry.first);
            if (!existing) { result.table.push_back(entry); continue; }
            if (existing->is_table() && entry.second.is_table()) {
                Value merged = MergeNode(*existing, entry.second, policy, childPath);
                for (auto& item : result.table) if (item.first == entry.first) item.second = merged;
                continue;
            }
            if (policy == Conflict::Error) throw std::runtime_error("合并冲突：" + childPath);
            if (policy == Conflict::Keep) continue;
            for (auto& item : result.table) if (item.first == entry.first) item.second = entry.second;
        }
        return result;
    }
    if (policy == Conflict::Error) throw std::runtime_error("合并冲突：" + (path.empty() ? "根节点" : path));
    return policy == Conflict::Keep ? base : patch;
}

void DiffNode(const Value& base, const Value& updated, const std::string& prefix, std::vector<Change>& changes) {
    if (base.is_table() && updated.is_table()) {
        std::vector<std::string> all;
        for (const auto& entry : base.table) all.push_back(entry.first);
        for (const auto& entry : updated.table)
            if (std::find(all.begin(), all.end(), entry.first) == all.end()) all.push_back(entry.first);
        std::sort(all.begin(), all.end());
        for (const auto& key : all) {
            const Value* before = base.get(key);
            const Value* after = updated.get(key);
            std::string path = JoinPath(prefix, key);
            if (!before) changes.push_back({Change::Kind::Added, path, nullptr, after});
            else if (!after) changes.push_back({Change::Kind::Removed, path, before, nullptr});
            else DiffNode(*before, *after, path, changes);
        }
        return;
    }
    if (!Same(base, updated)) changes.push_back({Change::Kind::Changed, prefix, &base, &updated});
}

void FlattenNode(const Value& node, const std::string& key, std::vector<FlatNode>& output) {
    FlatNode item;
    item.key = key;
    if (node.is_table() || node.is_array()) {
        item.kind = 0;
        item.child_count = node.size();
        output.push_back(item);
        if (node.is_table()) {
            for (const auto& entry : node.table) FlattenNode(entry.second, entry.first, output);
        } else {
            for (const auto& child : node.array) FlattenNode(child, std::string(), output);
        }
        return;
    }
    switch (node.type) {
    case Type::String: item.kind = 1; item.value_str = node.text; break;
    case Type::Int: item.kind = 2; item.value_i64 = node.integer; break;
    case Type::Float: item.kind = 3; item.value_f64 = node.floating; break;
    case Type::Bool: item.kind = 2; item.value_i64 = node.boolean ? 1 : 0; break;
    default: throw std::logic_error("未知的值类型");
    }
    output.push_back(item);
}

} // namespace

Error::Error(std::string message, std::size_t line, std::size_t column, std::size_t offset)
    : std::runtime_error(std::move(message)), line(line), column(column), offset(offset) {}

Value Value::Bool(bool value) { Value v; v.type = Type::Bool; v.boolean = value; return v; }
Value Value::Int(std::int64_t value, std::string raw) { Value v; v.type = Type::Int; v.integer = value; v.text = std::move(raw); return v; }
Value Value::Float(double value, std::string raw) { Value v; v.type = Type::Float; v.floating = value; v.text = std::move(raw); return v; }
Value Value::String(std::string value) { Value v; v.type = Type::String; v.text = std::move(value); return v; }
Value Value::Array(std::vector<Value> items) { Value v; v.type = Type::Array; v.array = std::move(items); return v; }
Value Value::Table(std::vector<Entry> entries) { Value v; v.type = Type::Table; v.table = std::move(entries); return v; }

const Value* Value::get(const std::string& key) const noexcept {
    if (type != Type::Table) return nullptr;
    for (const auto& entry : table) if (entry.first == key) return &entry.second;
    return nullptr;
}
Value* Value::get(const std::string& key) noexcept {
    return const_cast<Value*>(static_cast<const Value*>(this)->get(key));
}
const Value* Value::at(std::size_t index) const noexcept {
    return type == Type::Array && index < array.size() ? &array[index] : nullptr;
}
Value* Value::at(std::size_t index) noexcept {
    return const_cast<Value*>(static_cast<const Value*>(this)->at(index));
}
bool Value::as_bool() const { if (type != Type::Bool) throw TypeError("值不是布尔"); return boolean; }
std::int64_t Value::as_int() const { if (type != Type::Int) throw TypeError("值不是整数"); return integer; }
double Value::as_float() const { if (type != Type::Float) throw TypeError("值不是浮点"); return floating; }
const std::string& Value::as_string() const { if (type != Type::String) throw TypeError("值不是字符串"); return text; }
bool Value::as_bool_or(bool fallback) const noexcept { return type == Type::Bool ? boolean : fallback; }
std::int64_t Value::as_int_or(std::int64_t fallback) const noexcept { return type == Type::Int ? integer : fallback; }
double Value::as_float_or(double fallback) const noexcept { return type == Type::Float ? floating : fallback; }
std::string Value::describe() const { return TypeName(type); }

Value parse(const std::string& source) { return Parser(source).Parse(); }

Value parse_file(const std::string& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("无法读取文件：" + path);
    std::string source((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return parse(source);
}

std::string write(const Value& root, const Options& options) {
    std::string out;
    if (options.header) out += "type tie<data>\n";
    WriteValue(root, options, 0, out);
    out.push_back('\n');
    return out;
}

void write_file(const std::string& path, const Value& root, const Options& options) {
    std::string temp = path + ".td-cpp.tmp";
    {
        std::ofstream stream(temp, std::ios::binary | std::ios::trunc);
        if (!stream) throw std::runtime_error("无法写入临时文件：" + temp);
        std::string content = write(root, options);
        stream.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!stream) { stream.close(); std::filesystem::remove(temp); throw std::runtime_error("写入临时文件失败：" + temp); }
    }
    std::error_code error;
    std::filesystem::rename(temp, path, error);
    if (error) {
        std::filesystem::remove(path, error);
        std::filesystem::rename(temp, path, error);
    }
    if (error) {
        std::filesystem::remove(temp);
        throw std::runtime_error("替换文件失败：" + path + "：" + error.message());
    }
}

std::string format(const std::string& source, const Options& options) { return write(parse(source), options); }

const Value* find(const Value& root, const std::string& path) {
    const Value* current = &root;
    for (const auto& token : PathTokens(path)) {
        if (!token.empty() && token[0] == '[') {
            std::size_t index = 0;
            auto result = std::from_chars(token.data() + 1, token.data() + token.size() - 1, index);
            if (result.ec != std::errc()) throw Error("数组下标无效", 0, 0, 0);
            current = current->at(index);
        } else current = current->get(token);
        if (!current) return nullptr;
    }
    return current;
}
Value* find(Value& root, const std::string& path) {
    return const_cast<Value*>(find(static_cast<const Value&>(root), path));
}

std::vector<std::string> keys(const Value& table) {
    if (!table.is_table()) throw TypeError("keys 只接受表");
    std::vector<std::string> result;
    for (const auto& entry : table.table) result.push_back(entry.first);
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<Issue> validate(const Value& root, const std::vector<SchemaField>& schema) {
    std::vector<Issue> issues;
    ValidateNode(root, schema, std::string(), issues);
    return issues;
}

Value merge(const Value& base, const Value& patch, Conflict policy) { return MergeNode(base, patch, policy, std::string()); }

std::vector<Change> diff(const Value& base, const Value& updated) {
    std::vector<Change> changes;
    DiffNode(base, updated, std::string(), changes);
    return changes;
}

std::vector<FlatNode> flatten(const Value& root) {
    std::vector<FlatNode> output;
    FlattenNode(root, std::string(), output);
    return output;
}

} // namespace td
