# memory_limits - 可选资源限制

+ 名称: memory_limits
+ 命名空间: `scl2`
+ 文档版本: `0.1.0`

## CMake 配置信息

| 项目 | 值 |
|---------|---------|
| 命名空间 | `SharedCppLib2` |
| 库名称 | `memory_limits` |

包含方式:
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(target SharedCppLib2::memory_limits)
```

## 描述

包含 `<SharedCppLib2/memory_limits.hpp>` 即可使用限制结构和能力检测。下例还需要链接 `SharedCppLib2::json2` 和 `SharedCppLib2::zlib`。
原有调用保持默认行为。`memory_limits{}` 和 `compatible()` 都不增加限制。
大小上限为零时只允许零用量。格式自带的检查和 JSON2 原有的 256 层上限始终有效。

```cpp
#include <SharedCppLib2/json2.hpp>
#include <SharedCppLib2/zlib.hpp>

auto limits = scl2::memory_limits::untrusted();
limits.max_depth = 48;
limits.max_output_bytes = 8u << 20;

auto data = scl2::decompress<scl2::zlib>(compressed, limits);
auto doc = scl2::json2::document::parse(
    data.toStdString(), scl2::json2::fidelity::semantic, limits);

static_assert(scl2::has_memory_limits<scl2::json2::document>);
static_assert(scl2::has_limited_decompression<scl2::zlib>);
```

## 计量方式

每次操作独立计数。下表限制逻辑大小。临时副本、容器预留容量、分配器开销和用户回调仍会额外占用内存。

| 字段 | `untrusted()` | 适用范围 |
| --- | ---: | --- |
| `max_input_bytes` | 16 MiB | 文档输入、XKeyDB 整个文件、PNG 文件、JSON Pointer 路径、zlib 压缩输入 |
| `max_output_bytes` | 64 MiB | 解压输出、XKeyDB 原始载荷、PNG 扫描线及 RGBA 像素，后两者分别检查 |
| `max_depth` | 128 | 根为第 0 层，包含 TOML 点分路径。JSON Pointer 按路径段数计算 |
| `max_nodes` | 250,000 | 解析的值（含重复项）、XML 元素及属性和子节点、TOML 表和值、指针新增槽位、保留的 PNG 附属块或数据库键 |
| `max_pixels` | 16,777,216 | PNG 宽乘高 |
| `max_array_growth` | 65,536 | 单个 JSON Pointer 路径段增加的数组槽位 |
| `max_string_bytes` | 4 MiB | JSON 解码后的键和值、TOML 键和字符串的原文内容、XML 名称、属性值原文、文本和 CDATA |

将限制作为最后一个参数传给 `json::fromString/fromFile`、`json2::document::parse/from_file`、
`xml2::document::parse` 或 `toml::fromString/fromFile`。支持保真模式的接口需要显式传入模式。
文件重载在读取过程中检查大小。JSON Pointer 构造和写入分别受限，请同时使用
`json_pointer(path, limits)` 和 `apply(root, limits)`。写入中断后，之前的路径段可能已创建。
解析限制不约束后续编辑、复制、序列化或手动构造的树。

捕获 `scl2::resource_limit_exceeded` 后可读取 `kind` 和 `limit`。
XKeyDB 在读取前用 `db.set_memory_limits(limits)` 设置限制，超限时返回异常代码
`xkeydb_error::ResourceLimit`。指定输出上限而解压器不支持时为 `UnsupportedFormat`。
解压结果与文件头声明不符时为 `InvalidFormat`。

## 能力检测与独立使用

`has_memory_limits<T>` 识别 `memory_limits_type` 类型声明或 `set_memory_limits` 设置函数。
`has_memory_limit_setter<T>` 检查实例设置函数。`accepts_memory_limits<F, Args...>`
检查确定签名的可调用对象能否追加限制参数。压缩模块用 `has_limited_decompression<T>`
和 `has_limited_streamed_decompression<T>` 检查实际接口。
`compression_provider::from<T>()` 自动识别受限解压重载，也可给 `from` 传入第三个回调。
回调必须在扩容前检查上限。类型擦除后用 `hasLimitedDecompression()` 查询。

`zlib::stream_type(codec_dir::Decompress, limits)` 跨多次输入累计计数，在校验通过后一次交付输出。
失败后请丢弃该实例。`streamed_decompress<zlib>(in, out, limits)` 使用同一限制。
PNG 始终按扫描线预期长度限制解压。zlib 接受单个流，不支持预置字典或尾随字节。

独立复制解析器时可省略两个公共头，保留原有接口。要用受限解析，附带 `memory_limits.hpp`。
文件重载还需要 `limited_read.hpp`。所有编译单元应使用一致的头文件集合。
升级后请重新编译使用方。原先直接取函数地址的代码可能需要显式选择重载签名。

## 网络缓冲

```cpp
auto policy = network::http::server_limits::untrusted();
policy.max_connections = 32;
server.set_limits(policy);
framing::delimiter_framer lines("\r\n", 8192);
```

服务端预设允许 128 个连接，暂存请求和响应合计 64 MiB。请求头、请求体、空闲和写入时限依次为
10、60、30 和 60 秒。`tick()` 检查时限并关闭超限连接，单项时限设为零即可关闭该项。
保留原有的 64 KiB 请求头和 8 MiB 请求体上限。业务回调需要自行约束资源使用。

分帧器按载荷计数，允许分隔符跨块。超限时清空当前半帧并抛出异常，该次 `push` 不返回任何帧。
调用方仍需限制单次输入块的大小。
