# SHARED CPP Library 2 (SharedCppLib2)

Other languages: [English](README.md)

**作者**: Tianming ([GitHub](https://github.com/Tianming-Wu))

**项目页面**: [GitHub 仓库](https://github.com/Tianming-Wu/SharedCppLib2)

[事件子系统](event/README.md) 默认关闭。使用 `-DSCL2_BUILD_EVENT=ON` 随库构建，或执行 `cmake -S event -B build/event-only` 独立构建。

> [!NOTE]
> 这个库是我许多项目的依赖项。您需要先安装此库才能使用那些项目，或者利用[自动依赖获取](doc/zh_CN/cmake/autofetch.md)功能。

> [!WARNING]
> 如果您遇到一些奇怪的行为，请确保您正在使用正确的构建配置（Debug/Release）来构建库和您的项目。这是一个常见错误，即使在更新库之后，旧的错误仍然会出现，因为这个库被配置为同时保留 Debug 和 Release 的二进制文件（以便于开发）。

> [!NOTE]
> 由于早期开发中采用了一些不良的版本管理策略，某些提交（甚至标签）可能无法编译（或在某些平台上）。如果您在未修改源代码的情况下遇到一些编译错误，请在 GitHub 上提出问题，我会尝试修复它。

**免费软件，不提供任何担保。** 部分模块可能不完整。

您可以将此库用于个人或商业用途。欢迎注明出处，但这不是必须的。

## 概述

一个为性能和易用性设计的现代 C++ 实用程序库集合。基于 C++23 标准构建。

这个项目的部分模块基本上是在“重新发明轮子”。目的是为了学习。

这个库是建立在标准库之上的，并且正在构建属于自己的 API 集合。SharedCppLib2 API 设计旨在极其易于使用，并且学习成本低。查看 [API 参考](doc/zh_CN/api_reference.md) 获取详细信息。

我仍然会尽力保证 API 设计尽可能简单易用。

## 核心模块

- **[`ansiio`](doc/zh_CN/ansi.md)** - ANSI 终端输出和格式化
- **[`color`](doc/zh_CN/color.md)** - 颜色类型、常量和转换
- **[`stringlist`](doc/zh_CN/stringlist.md)** - 增强型字符串操作，提供类似 Qt 的 API
- **[arguments](doc/zh_CN/arguments.md)** - 声明式命令行解析，支持类型化选项、位置参数与嵌套子命令
- **[i18n](doc/zh_CN/i18n.md)** - JSON 语言目录
- **[`translation`](doc/zh_CN/translation.md)** - 内嵌 .lang 词表、延迟格式化和可选资源包
- **[`aes`](doc/zh_CN/aes.md)** - AES 加密（128/192/256-bit，ECB/CBC）
- **`base64`** - Base64 编码和解码工具
- **[`bytearray`](doc/zh_CN/bytearray.md)** - 二进制数据管理和序列化
- **[`sha256`](doc/zh_CN/sha256.md)** - SHA-256 加密哈希实现
- **[`crc32`](doc/zh_CN/crc32.md)** - CRC-32 校验和实现
- **[`hmac`](doc/zh_CN/hmac.md)** - 基于哈希提供者的 Header-only HMAC 实现
- **[windigisign](include/windigisign.hpp)** - 验证 Windows 文件签名，获取签名者公钥指纹
- **[`logt`](doc/zh_CN/logt.md)** - 高性能异步日志记录
- **[`logc`](doc/zh_CN/logc.md)** - 为 logt 提供彩色控制台输出
- **`indexer`** - 数据索引和搜索工具
- **[`regexfilter`](doc/zh_CN/regexfilter.md)** - 基于正则表达式的黑名单/白名单过滤
- **[atxsort.hpp](include/atxsort.hpp)** - `scl2::sort` 命名空间下的排序算法
- **[`ini`](doc/zh_CN/ini.md)** - INI 配置解析与写入库
- **[`json`](doc/zh_CN/json.md)** - JSON 解析、操作和序列化（早期开发）
- **[`yaml`](doc/zh_CN/yaml.md)** - YAML 1.2 解析器，支持流式读取（早期开发）
- **[`toml`](doc/zh_CN/toml.md)** - TOML 解析与序列化（早期开发）
- **[`memory_limits`](doc/zh_CN/memory_limits.md)** - 可选的解析、解压和网络缓冲限制
- **[`json2`](doc/zh_CN/json2.md)** - 无损 JSON：保留原文，改过之后写回去只有改动处不同（早期开发）
- **[`settings`](doc/zh_CN/settings.md)** - 绑定到一个文件的设置对象：嵌套键、带类型的读取，JSON / TOML / INI / xkeydb 共用一个接口
- **[`encoding`](doc/zh_CN/encoding.md)** - 编码边界：内部一律 UTF-8，只在边界上转换（路径、代码页、BOM、控制台）
- **[filesystem](doc/zh_CN/abstractfs_catalog.md)** - 用 `list_directory()` 枚举本地目录和 Windows NTFS 索引
- **[abstractfs](doc/zh_CN/abstractfs_catalog.md)** - 支持共享文件引用和 `.afs` 快照的虚拟目录，通过 `abstractfs_json` 导入和导出 JSON
- **[`resourced`](doc/zh_CN/resourced.md)** - 具名资源与分层来源（二进制里的块、包文件、裸文件目录），对已在内存中的块零拷贝取用，Windows 上把字节直接变成窗口图标
- **`platform`** - 跨平台工具和抽象层
- **[`process`](doc/zh_CN/process.md)** - 子进程管理与管道标准流读写（参考 QProcess）
- **[network](doc/zh_CN/network.md)** - 网络地址、域名解析、TCP 和 UDP
- **[network_http](doc/zh_CN/http.md)** - HTTP 客户端和服务端，通过 `network_io` 传输文件
- **[network_ws](doc/zh_CN/ws.md)** - 收发文本与二进制消息的 WebSocket 客户端
- **[`unixsocket`](doc/zh_CN/unixsocket.md)** - 本地（AF_UNIX）套接字，仅限 POSIX
- **[`pipe`](doc/zh_CN/pipe.md)** - 命名管道：一个服务端、多个客户端，仅限 Windows
- **[`serial`](doc/zh_CN/serial.md)** - 串口作为一条流：线路参数、超时、调制解调器线，Windows 与 POSIX
- **`xml`** - XML 解析和序列化库（开发中）（警告：虽然模块基本功能正常，但某些函数尚不安全，可能导致崩溃。）
- **[framing](doc/framing.md)** - 按分隔符拆分串口等字节流中的消息（仅需头文件，英文文档）
- **[xml2](doc/zh_CN/xml2.md)** - 保留原始文本的 XML 解析和编辑
- **[event](event/README.md)** - 可选事件循环、排队信号、语言变更和 Windows 管道适配器
- **[`bitmap`](doc/zh_CN/bitmap.md)** - 像素位图容器与绘制支持（BMP 读写）
- **[`barcode`](doc/zh_CN/barcode.md)** - 一维条码编码器（Code 39、Code 128、EAN-13 / UPC-A / EAN-8，含护线）
- **[`qrcode`](doc/zh_CN/qrcode.md)** - 二维码编码器（Reed-Solomon 纠错）
- **[`png`](doc/zh_CN/png.md)** - PNG 图像编解码器（解码 + 编码），工作在 `bitmap<rgba8>` 上
- **[`xkeydb`](doc/zh_CN/xkeydb.md)** - 绑定文件的键值数据库（值用 `variant`，可选压缩、校验与加密）
- **[`compression`](doc/zh_CN/compression.md)** - 压缩 provider 与算法标识符，供运行期选择算法

## 已弃用模块

- `eventloop` - 已移至独立项目
- `tasker` - 子线程任务管理器（不再维护）

## 安装

### 1. 克隆仓库
```bash
git clone https://github.com/Tianming-Wu/SharedCppLib2
cd SharedCppLib2
```

### 2. 构建和安装

**调试版本：**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
cmake --install build
```

**发布版本：**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build
```

> [!NOTE]
> 在 Windows 上，请在管理员提示符下运行，或在 Windows 11 上启用并使用 `sudo`。`--config` 参数仅适用于多配置生成器（如 Visual Studio - MSVC）。

> [!WARNING]
> 如果您遇到一些奇怪的行为，请确保您正在使用正确的构建配置（Debug/Release）来构建库和您的项目。这是一个常见错误，即使在更新库之后，旧的错误仍然会出现，因为这个库被配置为同时保留 Debug 和 Release 的二进制文件（以便于开发）。

### 3. 在您的项目中使用

**CMakeLists.txt：**
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(您的目标 SharedCppLib2::basic)
```

使用下列安装目标时加上 `SharedCppLib2::` 前缀，名称区分大小写。

| 分类 | CMake 目标 |
| --- | --- |
| 基础与工具 | `basic`, `api`, `abstract`, `arguments`, `bits`, `cache`, `condition`, `console`, `debug`, `engineering`, `exexception`, `indexer`, `multindex`, `orderedmap`, `percentage`, `platform`, `RAII`, `regexfilter`, `rerr`, `singleinst`, `structural_binding`, `typemask`, `types`, `undostack` |
| 文本、日志与本地化 | `encoding`, `i18n`, `translation`, `logc`, `logh`, `logt` |
| 数据格式与存储 | `base64`, `datauri`, `ini`, `json`, `json2`, `keydb`, `memory_limits`, `settings`, `toml`, `uri`, `xkeydb`, `xml`, `xml2`, `yaml` |
| 文件与进程 | `abstractfs`, `abstractfs_json`, `file`, `fileio`, `filesystem`, `perm`, `process`, `resourced` |
| 网络与通信 | `network`, `network_core`, `network_dns`, `network_http`, `network_io`, `network_tcp`, `network_udp`, `network_ws`, `pipe`, `serial`, `unixsocket` |
| 图像与压缩 | `barcode`, `bitmap`, `compression`, `png`, `qrcode`, `zlib` |
| 哈希与加密 | `aes`, `crc32`, `hmac`, `sha1`, `sha256`, `sha512` |
| 仅 Windows | `windigisign` |

`pipe` 接口仅适用于 Windows，`unixsocket` 仅适用于 POSIX。可选的[事件子系统](event/README.md)使用 `scl2event::` 命名空间。

### 4. 代码示例
```cpp
#include <SharedCppLib2/stringlist.hpp>

int main(int argc, char** argv) {
    scl2::stringlist args(argc, argv);
    // 处理命令行参数
    return 0;
}
```

### 5. HMAC 示例（使用 SHA256 作为 provider）

`hmac` 本身与具体哈希算法解耦。下面示例仅演示使用 `sha256` 作为 provider。

```cpp
#include <SharedCppLib2/hmac.hpp>
#include <SharedCppLib2/sha256.hpp>

scl2::bytearray key(std::string("secret-key"));
scl2::bytearray payload(std::string("binary-message"));

scl2::bytearray tag = scl2::hmac<scl2::sha256>::compute(payload, key);
```

关于验签时的常量时间比较，请参考：
- [constant_time_compare](doc/zh_CN/constant_time_compare.md)

详细的文档可在头文件的注释中找到，或者查看 `doc/zh_CN` 目录下的文档。


## 已知问题：
- 可能无法在 gcc / clang 上编译，因为 gcc 采用了与 MSVC 不同的模板实例化策略，导致某些模板无法通过编译期检查。在可用的时候，尽量使用 MSVC 编译器。作者会定期进行相关测试，并尝试修复相关编译问题。
- HTTPS 实现已从 mainstream 正式放弃，但是预留了 http 集成接口。后续可能会有 OpenSSL 兼容集成，分到独立项目中。

**完整更新日志**: [CHANGELOG.md](CHANGELOG.md) （也可能缺少维护）