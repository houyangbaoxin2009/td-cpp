// td-cpp —— tie:data 明文数据格式的 C++ 读写库
// Copyright (C) 2026 houyangbaoxin2009
// 本作品按 TPL-2.3 发布，完整条款见仓根 LICENSE。
//
// 唯一语法依据：tie 语言规范第 17.1 节（td 与 tie:data）——正文是 tie 的表
// 字面量，键为带引号的字符串，键后为冒号，注释为 //。
#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace td {

enum class Type : int { Bool, Int, Float, String, Array, Table };

struct Value;
using Entry = std::pair<std::string, Value>;

struct TypeError : std::logic_error {
    explicit TypeError(const std::string& message) : std::logic_error(message) {}
};

// 解析错误带位置；所有非法输入都会抛错，不静默退化成空文档。
struct Error : std::runtime_error {
    std::size_t line = 0;
    std::size_t column = 0;
    std::size_t offset = 0;
    Error(std::string message, std::size_t line, std::size_t column, std::size_t offset);
};

struct Value {
    Type type = Type::Table;
    bool boolean = false;
    std::int64_t integer = 0;
    double floating = 0;
    std::string text;                 // 字符串值，或数值字面量原文
    std::vector<Value> array;
    std::vector<Entry> table;

    static Value Bool(bool value);
    static Value Int(std::int64_t value, std::string raw = {});
    static Value Float(double value, std::string raw = {});
    static Value String(std::string value);
    static Value Array(std::vector<Value> items = {});
    static Value Table(std::vector<Entry> entries = {});

    // 缺席返回 nullptr，绝不返回一个看起来正常的默认值。
    const Value* get(const std::string& key) const noexcept;
    Value* get(const std::string& key) noexcept;
    const Value* at(std::size_t index) const noexcept;
    Value* at(std::size_t index) noexcept;

    // 类型不符抛 TypeError；需要显式回退时用 as_*_or。
    bool as_bool() const;
    std::int64_t as_int() const;
    double as_float() const;
    const std::string& as_string() const;
    bool as_bool_or(bool fallback) const noexcept;
    std::int64_t as_int_or(std::int64_t fallback) const noexcept;
    double as_float_or(double fallback) const noexcept;

    bool is_table() const noexcept { return type == Type::Table; }
    bool is_array() const noexcept { return type == Type::Array; }
    std::size_t size() const noexcept { return type == Type::Array ? array.size() : table.size(); }
    std::string describe() const;
};

struct Options {
    bool pretty = true;               // 缩进与换行
    std::string indent = "    ";
    bool trailing_comma = true;       // 末尾逗号
    bool insertion_order = false;     // 默认按码点序输出，保证确定性
    bool header = false;              // 是否写 type tie<data>
    bool preserve_raw = true;         // 数值字面量原文保真
};

// 读写入口：非法输入抛 Error，写文件先写临时名再替换。
Value parse(const std::string& source);
Value parse_file(const std::string& path);
std::string write(const Value& root, const Options& options = {});
void write_file(const std::string& path, const Value& root, const Options& options = {});
std::string format(const std::string& source, const Options& options = {});

// 路径查询：a.b[2].c，缺席返回 nullptr；路径语法错误抛 Error。
const Value* find(const Value& root, const std::string& path);
Value* find(Value& root, const std::string& path);
std::vector<std::string> keys(const Value& table);   // 按码点序

// 模式校验：字段类型、必填、范围、枚举与嵌套表。
struct SchemaField {
    std::string key;
    Type type = Type::String;
    bool required = false;
    bool has_min = false;
    double minimum = 0;
    bool has_max = false;
    double maximum = 0;
    std::vector<std::string> choices;                 // 非空则限制字符串取值
    std::vector<SchemaField> fields;                  // type == Table 时递归
};
struct Issue {
    std::string path;
    std::string message;
};
std::vector<Issue> validate(const Value& root, const std::vector<SchemaField>& schema);

// 深合并与结构差异。数组按整体替换，不做逐项合并。
enum class Conflict { Replace, Keep, Error };
Value merge(const Value& base, const Value& patch, Conflict policy = Conflict::Replace);
struct Change {
    enum class Kind { Added, Removed, Changed } kind = Kind::Changed;
    std::string path;
    const Value* before = nullptr;
    const Value* after = nullptr;
};
std::vector<Change> diff(const Value& base, const Value& updated);

// 规范第 17.1 节的 DFS 六列平铺视图，供 zd 编解码与对拍使用。
struct FlatNode {
    int kind = 0;                     // 0 表/数组，1 字符串，2 整数，3 浮点
    std::string key;
    std::int64_t value_i64 = 0;
    double value_f64 = 0;
    std::string value_str;
    std::size_t child_count = 0;
};
std::vector<FlatNode> flatten(const Value& root);

} // namespace td
