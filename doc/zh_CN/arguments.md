# arguments — 声明式命令行解析

[English](../arguments.md)

先声明选项、开关和位置参数，再调用 `parse`。需要 C++23。

```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(converter PRIVATE SharedCppLib2::arguments)
```

```cpp
#include <arguments.hpp>
#include <iostream>

int main(int argc, char** argv) {
    scl2::arguments args("Image converter");
    std::string output;
    auto input = args.addPositional("input");
    args.addParameter({"-o", "--output"}, output).required().metavar("FILE");
    auto quality = args.addParameter<int>({"-q", "--quality"}).defaultValue(90).range(1, 100);
    auto verbose = args.addFlag({"-v", "--verbose"});

    if (auto result = args.parse(argc, argv); !result)
        return result.exitCode();

    if (*verbose)
        std::cout << *input << " -> " << output << " (" << *quality << ")\n";
}
```

```console
$ converter input.png -o output.jpg -v
input.png -> output.jpg (90)
```

## 从旧版迁移

构造函数现在接受可选的程序描述。把 `argc, argv` 移到最后的 `parse` 调用，
将第三个默认值参数改为 `.defaultValue(...)`。解析成功后可用 `.provided()`
判断用户是否显式提供了参数。用 `.choices(...)` 替代 `addEnum`，用嵌套
`addCommand` 替代主命令和次命令。旧查询接口和解析策略已移除，调用方需要重新编译。

## 值与所有权

`addParameter<int>("port")` 由解析器保存值。已有 `int port` 时，
`addParameter("port", port)` 直接绑定该变量。两种方式都返回可复制的
`scl2::argument_handle<int>`。使用句柄期间需要保持解析器和外部变量存活。
后续注册其他参数不会使句柄失效。

- `value()`、`*` 和 `->` 直接访问目标，均有 const 重载。
  `provided()` 和 `count()` 反映最近一次成功解析时的显式传入情况。
- 缺省时外部变量保留当前值，读取前请确保已初始化。内部值执行值初始化。
  开关重置为 false，计数器归零，optional 重置为 nullopt。
  显式默认值在每次缺省时生效。默认值为 true 的开关在出现时写入 false。
- 只写入当前命令路径上的参数，未选中命令的出现次数归零。
  帮助、版本和输入错误均保留上一次成功的值、次数和命令路径。
  所有转换和校验通过后才写入。自定义回调的副作用和赋值运算符抛出的异常无法回滚。

## 语法

```cpp
scl2::arguments args;
args.requireCommand();
auto verbosity = args.addCount("-v").global();
auto& build = args.addCommand({"build", "b"});
auto includes = build.addParameter<std::vector<std::string>>("-I").append();
auto files = build.addPositional<std::vector<std::string>>("files")
                  .nargs(scl2::nargs::oneOrMore);

auto result = args.tryParse({"tool", "b", "-vv", "-Iinc", "-I", "sdk", "--", "-main.cpp"});
// args.command() == "build", *verbosity == 2, includes.count() == 2
// *includes == {"inc", "sdk"}, files->front() == "-main.cpp"
```

- 无前缀的选项名自动补为 `--name`。短别名需要显式注册。支持 `--key=value`、
  `--key value`、`-kvalue` 和组合短选项。组合中第一个需要值的选项会取走其余字符。
  注册前调用 `args.setStyle(scl2::argument_style::windows)` 可额外支持显式注册的
  斜杠选项，例如 `/out:file`。
- 开关不会取走下一个词。数值可以用空格分隔的负数。形似选项的字符串可写成
  `--key=--text`。空字符串是有效的值。`--` 终止选项和子命令识别。
  `addRemainder("tail")` 从第一个剩余位置参数开始原样接收所有后续词。
- 普通标量位置参数默认必填，命名选项使用 `.required()` 标记必填。
  `std::array<T,N>` 接收 N 个值。向量和对应字符类型的 SCL2 字符串列表作为命名选项时
  每次接受一个值，作为位置参数时默认接受至少一个值。用 `.nargs(n)` 指定数量，
  或使用 `scl2::nargs` 的 `optional`、`zeroOrMore`、`oneOrMore`。
  变长选项会连续取走普通词，可用 `--` 分隔后续位置参数。
- 重复选项默认取最后一次的值。列表可用 `.append()` 追加，或用
  `.rejectDuplicates()` 禁止重复。`addCount` 统计出现次数。
  `.conflictsWith("--other")` 和 `.requiresParameter("--other")` 按显式出现情况检查互斥与依赖。
- 子命令可以嵌套。父选项需要写在子命令之前，标记为 `.global()` 后也能在后代命令中使用。
  `commandPath()` 返回各级命令的首个注册名称。需要强制选择命令时，在相应层调用 `requireCommand()`。

## 跨参数约束

```cpp
scl2::arguments args;
auto file = args.addParameter({"-f", "--file"});
auto stdio = args.addFlag("--stdio");
auto type = args.addParameter("--type");
args.atMostOne(file, stdio).message("Choose one input source");
type.requiresParameter(file).message("--type requires --file");
```

此处允许不选输入源。若必须选择一个，将 `atMostOne` 改为 `exactlyOne`。
两个参数互斥也可写成 `file.conflictsWith(stdio)`。用 `atLeastOne` 表达至少一个，
用 `allOrNone` 表达全部出现或全部缺省。依赖多个参数时可用 `requiresAny` 或
`requiresAll`。同一个句柄可以参与多条规则。集合只统计显式出现的成员，
同一参数重复出现或用了多个别名也只算一个成员。

```cpp
using namespace scl2::arg_rules;
auto mode = args.addParameter("--mode").choices({"file", "stream"});
args.when(mode.equals("file")).require(file).forbid(stdio);
args.require(implies(mode.equals("stream"), present(stdio) && !present(file)));
```

用 `!`、`&&`、`||` 和 `implies` 组合条件。`present` 只判断是否显式提供。
`equals` 比较本次转换结果或显式默认值。参数缺省且没有声明默认值时，
即使外部变量恰好保留了相同的值，比较也返回 false。
所有参数转换完成后、写入目标变量前，按照注册顺序检查句柄规则，首次失败即返回。
规则可以引用当前命令的参数和从祖先继承的全局参数。
涉及继承选项的规则应在子命令注册，从根解析器发起解析。

## 转换与校验

支持字符类型匹配的标准和 SCL2 字符串、文件路径、整数、浮点和布尔值
（`true/false`、`yes/no`、`on/off`、`1/0`）。
可用 `.converter(fn)` 转换标量或列表元素，也可特化 `scl2::argument_converter<T>`
并提供静态 `parse`，或实现 `deserialize` / `deserialise`。
转换失败时抛出标准异常。目标类型应支持默认构造、复制和赋值。

字符串可用 `.choices({"red", "green"})` 限制取值，枚举可用
`.choices({{"low", Level::low}, {"high", Level::high}})`，也可传入已有的
`scl2::strenum` 映射。`.range(low, high)` 包含两个端点。
`.validate(predicate, message)` 检查最终的类型化结果。

## 输入与诊断

所有输入形式都在下标零处包含程序名。支持 argc/argv、字符串 span、字符串列表和初始化列表。
宽字符使用 `scl2::warguments`。Windows 的 `parseProcessArguments()` 读取进程的 Unicode
命令行，窄字符版本将其转换为 UTF-8。显式传入的 argv 按原样使用。

`parse` 将帮助和版本写入标准输出，将错误写入标准错误流。`tryParse` 静默解析。
`parseKnown` 静默解析并在 `remaining` 中按输入顺序保留未匹配的词。
解析器不会退出进程。仅成功时结果转为 true。帮助和版本的退出码为 0，输入错误为 2。
可读取 `status`、`code`、`parameter`、`value`、`index`（选项或位置参数下标，无对应项时为 npos）
和 `message`。声明错误可能抛出标准异常。

句柄的 `.help(text)` 和 `.metavar(text)` 分别设置说明和占位符。
解析器的 `usage()` 和 `help()` 返回格式化文本。保留 `-h`、`--help` 和 `--version`，
调用 `setVersion(text)` 后启用版本输出。
