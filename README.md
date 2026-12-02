# td-cpp

tie:data（`.data.tie` / `.td`）明文数据格式的 C++17 读写库，零第三方依赖。

唯一语法依据是 **tie 语言规范第 17.1 节**：正文是 tie 的表字面量，键为带引号字符串，键后是冒号。库不接受 `key = value` 条目；`=` 只在顶层可选表名 `name = [...]` 处合法。

## 格式

```text
// pack.data.tie
type tie<data>
[
    "season": "S13",
    "count": 42,
    "ratio": 1.50e2,
    "active": true,
    "tags": ["a", "b"],
    "nested": [
        "x": 1,
    ],
]
```

支持：`//` 注释、条目间可选逗号与尾逗号、UTF-8 字符串、官方转义
（`\" \\ \n \t \r \0 \b \f \uXXXX`，含代理对）、整数后缀 `i8`…`u128`、
十六进制、浮点指数与 `f32`/`f64` 后缀、`true`/`false`、`zero`、`'字'`、
任意嵌套的表与数组。空 `[]` 按数组处理。

## API

| 接口 | 作用 |
| --- | --- |
| `td::parse` / `td::parse_file` | 解析文本或文件，非法输入抛 `td::Error`（含行、列、偏移） |
| `td::write` / `td::write_file` / `td::format` | 写出；`write_file` 先写临时名再替换；默认按键码点序，确定性输出 |
| `Value::get/at/as_*` | 严格类型访问；类型不符抛 `TypeError`，`as_*_or` 是显式回退 |
| `td::find` | `a.b[2].c` 路径查询；缺席返回 `nullptr`，非法路径抛错 |
| `td::keys` | 按键码点序遍历键 |
| `td::validate` | schema 校验：类型、必填、范围、枚举、嵌套、未声明字段 |
| `td::merge` | 深合并，冲突策略为替换 / 保留 / 抛错 |
| `td::diff` | 结构差异（新增 / 删除 / 修改），路径稳定 |
| `td::flatten` | 规范第 17.1 节的 DFS 六列平铺视图，供 zd 编解码与对拍 |

## 示例

```cpp
#include "td/td.h"

auto doc = td::parse("[ \"name\": \"预设\", \"opacity\": 0.68 ]");
double opacity = doc.get("opacity")->as_float();

td::Options options;
options.header = true;
td::write_file("preset.data.tie", doc, options);
```

## 构建与测试

```powershell
./build.ps1 -Toolchain 'D:\Tools\llvm-mingw-20261020-ucrt-x86_64'
```

也可用 CMake（任意 C++17 编译器）：

```bash
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

## License

本仓库使用 **Tie Public License 2.3（TPL-2.3）**，完整文本见 [LICENSE](LICENSE)。
This repository is distributed under the **Tie Public License 2.3 (TPL-2.3)** — see [LICENSE](LICENSE).
