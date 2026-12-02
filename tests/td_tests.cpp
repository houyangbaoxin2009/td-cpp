// td-cpp 自足测试，无第三方依赖。
// Copyright (C) 2026 houyangbaoxin2009，按 TPL-2.3 发布。
#include "td/td.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace {
int checks = 0;
int failures = 0;

void Check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << "\n";
    }
}
void CheckEqual(const std::string& actual, const std::string& expected, const std::string& name) {
    Check(actual == expected, name + " (实际: " + actual + ")");
}
template<class F> bool Throws(F&& function) {
    try { function(); } catch (...) { return true; }
    return false;
}

void TestSpecSyntax() {
    const char* source =
        "// pack.data.tie\n"
        "type tie<data>\n"
        "[\n"
        "    \"season\": \"S13\",\n"
        "    \"season_id\": \"2026-08\", // 行注释\n"
        "    \"author\": \"tie-lang\",\n"
        "]\n";
    auto doc = td::parse(source);
    Check(doc.is_table(), "规范示例是表");
    Check(doc.table.size() == 3, "规范示例三个键");
    Check(doc.get("season")->as_string() == "S13", "规范示例字符串值");
    Check(doc.get("author")->as_string() == "tie-lang", "规范示例注释后仍能解析");
    Check(!td::parse("[\"a\": 1]").is_array(), "带键的容器是表");
    Check(td::parse("[]").is_array(), "空容器是数组");
    Check(td::parse("[1, 2, 3,]").is_array(), "数组容忍尾逗号");
}

void TestRejectNonSpecSyntax() {
    Check(Throws([] { td::parse("[name = \"tdb\"]"); }), "拒绝裸标识符加等号");
    Check(Throws([] { td::parse("[\"name\" = \"tdb\"]"); }), "拒绝引号键加等号");
    Check(Throws([] { td::parse("type tie<class>\n[\"a\": 1]"); }), "拒绝非 data 文件头");
    Check(Throws([] { td::parse("[\"a\": 1, \"a\": 2]"); }), "拒绝重复键");
    Check(Throws([] { td::parse("[\"a\": 1"); }), "拒绝未闭合表");
    Check(Throws([] { td::parse("[\"a\": unknown]"); }), "拒绝未知字面量");
    Check(Throws([] { td::parse("[\"a\": 1.2.3]"); }), "拒绝非法浮点");
    Check(Throws([] { td::parse("[\"a\": \"\\q\"]"); }), "拒绝未知转义");
    Check(Throws([] { td::parse("[\"a\": \"\x01\"]"); }), "拒绝裸控制字符");
}

void TestErrors() {
    try {
        td::parse("type tie<data>\n[\n  \"a\": 1,\n  \"b\" 2,\n]\n");
        Check(false, "缺冒号应报错");
    } catch (const td::Error& error) {
        Check(error.line == 4, "错误行号准确");
        Check(error.column > 0 && error.offset > 0, "错误列与偏移存在");
        Check(std::string(error.what()).find("冒号") != std::string::npos, "错误消息说明原因");
    }
    Check(Throws([] {
        std::string bad = "[\"a\": \"\xC0\x80\"]"; // overlong UTF-8
        td::parse(bad);
    }), "拒绝非法 UTF-8");
}

void TestStringsAndNumbers() {
    auto doc = td::parse("["
        "\"text\": \"引号\\\" 反斜杠\\\\ 换行\\n 制表\\t 回车\\r 空\\0 退格\\b 换页\\f\","
        "\"unicode\": \"中文 \\u4E2D\\u6587 \\uD83D\\uDE00\","
        "\"i\": 7i32,"
        "\"f\": 1.50e2,"
        "\"flag\": true,"
        "\"trit\": zero,"
        "\"ch\": '中',"
        "]");
    std::string expectedEscapes = "引号\" 反斜杠\\ 换行\n 制表\t 回车\r 空";
    expectedEscapes.push_back('\0'); // 字面量里的 \0 会被 strlen 截断，逐段拼接
    expectedEscapes += " 退格\b 换页\f";
    Check(doc.get("text")->as_string() == expectedEscapes, "八种转义");
    Check(doc.get("unicode")->as_string() == "中文 中文 \xF0\x9F\x98\x80", "码点与代理对");
    Check(doc.get("i")->as_int() == 7 && doc.get("i")->text == "7i32", "整数后缀原文保真");
    Check(doc.get("f")->as_float() == 150.0 && doc.get("f")->text == "1.50e2", "浮点原文保真");
    Check(doc.get("flag")->as_bool(), "布尔字面量");
    Check(doc.get("trit")->as_int() == 0, "trit zero");
    Check(doc.get("ch")->as_int() == 0x4E2D, "字符字面量");
}

void TestWriteAndFormat() {
    auto doc = td::parse("[ \"z\": 1, \"a\": [ \"b\": true, ], ]");
    td::Options compact;
    compact.pretty = false;
    CheckEqual(td::write(doc, compact), "[\"a\": [\"b\": true], \"z\": 1]\n", "紧凑写出按键排序");
    td::Options pretty;
    pretty.header = true;
    std::string text = td::write(doc, pretty);
    Check(text.find("type tie<data>\n") == 0, "可写文件头");
    Check(text.find("\"a\"") < text.find("\"z\""), "可读写出按键排序");
    auto round = td::parse(text);
    Check(round.get("a")->get("b")->as_bool(), "往返后嵌套值不变");
    td::Options insertion;
    insertion.pretty = false;
    insertion.insertion_order = true;
    CheckEqual(td::write(doc, insertion), "[\"z\": 1, \"a\": [\"b\": true]]\n", "可保留插入序");
    CheckEqual(td::format("[ \"b\": 2, \"a\": 1 ]", compact), "[\"a\": 1, \"b\": 2]\n", "格式入口沿用解析结果");
}

void TestAccessAndQuery() {
    auto doc = td::parse("[\"vignette\": [\"opacity\": 0.68, \"curve\": \"gauss\"], \"list\": [10, 20]]");
    Check(td::find(doc, "vignette.opacity")->as_float() == 0.68, "点分路径查询");
    Check(td::find(doc, "list[1]")->as_int() == 20, "数组下标查询");
    Check(td::find(doc, "list[9]") == nullptr, "越界返回空指针");
    Check(td::find(doc, "missing") == nullptr, "缺席返回空指针");
    Check(Throws([] { td::find(td::parse("[\"a\": 1]"), "a[bad]"); }), "非法路径抛错");
    Check(Throws([&] { doc.get("vignette")->as_int(); }), "类型不符抛错");
    Check(doc.get("vignette")->as_int_or(7) == 7, "显式回退值");
    auto names = td::keys(doc);
    Check(names.size() == 2 && names[0] == "list" && names[1] == "vignette", "键按码点序");
}

void TestSchema() {
    td::SchemaField curve;
    curve.key = "curve"; curve.type = td::Type::String; curve.required = true;
    curve.choices = {"smoothstep", "gauss"};
    td::SchemaField opacity;
    opacity.key = "opacity"; opacity.type = td::Type::Float; opacity.required = true;
    opacity.has_min = true; opacity.minimum = 0; opacity.has_max = true; opacity.maximum = 1;
    td::SchemaField vignette;
    vignette.key = "vignette"; vignette.type = td::Type::Table; vignette.required = true;
    vignette.fields = {curve, opacity};
    auto good = td::parse("[\"vignette\": [\"curve\": \"gauss\", \"opacity\": 0.68]]");
    Check(td::validate(good, {vignette}).empty(), "合法文档通过校验");
    auto bad = td::parse("[\"vignette\": [\"curve\": \"linear\", \"opacity\": 1.5], \"extra\": 1]");
    auto issues = td::validate(bad, {vignette});
    Check(issues.size() == 3, "枚举、范围与未声明字段各报一次");
    auto missing = td::parse("[]");
    Check(td::validate(missing, {vignette}).size() == 1, "必填字段报告");
}

void TestMergeDiffFlatten() {
    auto base = td::parse("[\"v\": [\"opacity\": 0.68, \"tint\": \"#000000\"], \"keep\": 1]");
    auto patch = td::parse("[\"v\": [\"tint\": \"#0E1628\"], \"add\": true]");
    auto merged = td::merge(base, patch);
    Check(merged.get("v")->get("opacity")->as_float() == 0.68, "深合并保留未覆盖字段");
    Check(merged.get("v")->get("tint")->as_string() == "#0E1628", "深合并覆盖命中字段");
    Check(merged.get("add")->as_bool() && merged.get("keep")->as_int() == 1, "新增字段与保留字段");
    Check(td::merge(base, patch, td::Conflict::Keep).get("v")->get("tint")->as_string() == "#000000", "Keep 策略保留旧值");
    Check(Throws([&] { td::merge(base, patch, td::Conflict::Error); }), "Error 策略抛冲突");
    auto changes = td::diff(base, merged);
    Check(changes.size() == 2, "差异包含修改与新增");
    Check(changes[0].kind == td::Change::Kind::Added && changes[1].path == "v.tint", "差异路径稳定");
    auto flat = td::flatten(base);
    Check(flat[0].kind == 0 && flat[0].child_count == 2, "根节点是容器且子元素数正确");
    auto opacity = std::find_if(flat.begin(), flat.end(), [](const td::FlatNode& node) { return node.key == "opacity"; });
    Check(opacity != flat.end() && opacity->kind == 3 && opacity->value_f64 == 0.68, "浮点节点落在第三列");
}

void TestFiles() {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "td-cpp-tests";
    std::filesystem::create_directories(dir);
    auto path = dir / "preset.data.tie";
    auto doc = td::parse("[\"name\": \"中文预设\", \"opacity\": 0.8]");
    td::write_file(path.string(), doc);
    auto loaded = td::parse_file(path.string());
    Check(loaded.get("name")->as_string() == "中文预设", "文件往返保留中文");
    Check(loaded.get("opacity")->as_float() == 0.8, "文件往返保留数值");
    std::filesystem::remove(path);
}

void TestOptionalName() {
    auto doc = td::parse("// 头\nname = [\n  \"a\": 1,\n]\n");
    Check(doc.get("a")->as_int() == 1, "可选顶层表名被剥离");
}
} // namespace

int main() {
    const std::pair<const char*, void (*)()> tests[] = {
        {"spec syntax", TestSpecSyntax},
        {"reject non-spec syntax", TestRejectNonSpecSyntax},
        {"errors", TestErrors},
        {"strings and numbers", TestStringsAndNumbers},
        {"write and format", TestWriteAndFormat},
        {"access and query", TestAccessAndQuery},
        {"schema", TestSchema},
        {"merge diff flatten", TestMergeDiffFlatten},
        {"files", TestFiles},
        {"optional name", TestOptionalName},
    };
    for (const auto& test : tests) {
        std::cout << "run: " << test.first << std::endl;
        test.second();
    }
    std::cout << "checks=" << checks << " failures=" << failures << "\n";
    return failures ? 1 : 0;
}
