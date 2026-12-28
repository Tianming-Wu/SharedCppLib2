# 普通目录、NTFS 索引和虚拟目录的统一枚举

普通目录和 NTFS 使用 `SharedCppLib2::filesystem`。虚拟目录链接 `SharedCppLib2::abstractfs`。同一张照片可以同时出现在日期和标签目录中，磁盘上的位置保持不变。

```cpp
#include <SharedCppLib2/abstractfs_catalog.hpp>

using scl2::filesystem::list_directory;
namespace fs = std::filesystem;

scl2::abstractfs::catalog photos;
photos.add("date/2026/a.jpg", fs::absolute("photos/a.jpg"));
if (auto photo = photos.resolve("date/2026/a.jpg"))
    photos.link("tag/travel/a.jpg", *photo);

auto native = list_directory("photos");
auto tagged = list_directory(photos, "tag/travel");

#ifdef OS_WINDOWS
// Given an existing ntfs_frn_index and a directory FRN from that index
auto children = list_directory(index, parent_frn);
#endif
```

三个调用都返回 `directory_listing`，即直接子项的列表或错误码。每项包含文件名、类型和可选的来源内标识。
顺序未指定。普通目录枚举不跟随子项符号链接。NTFS 查询每次扫描一次当前 FRN 索引，返回子项的 FRN，
重解析点标为未知类型。批量扫描整个卷仍建议直接用卷迭代器。USN 增量更新由索引负责。

虚拟路径相对于空路径表示的根目录，拒绝绝对路径、点和双点分量。添加文件时自动创建父目录。
文件引用保存绝对磁盘路径或内联字节。`resolve` 返回共享句柄，移动或销毁目录后仍有效。
解析本身不读盘，磁盘路径指向读取时的内容，调用方需要处理文件被移动或删除的情况。
空文件、目录和条目缺失有不同的结果。

## 持久化和交换格式

建议使用 `.afs`（`catalog::extension`），保存时使用传入的原路径。JSON 为可选功能，链接
`SharedCppLib2::abstractfs_json` 即可同时使用两种格式。内存中的 JSON 文本用 `to_json` 和 `from_json` 转换。

```cpp
#include <SharedCppLib2/abstractfs_catalog.hpp>
#include <SharedCppLib2/abstractfs_json.hpp>

namespace afs = scl2::abstractfs;
afs::catalog library;
library.add("notes/a", scl2::bytearray("abc"));
library.link("recent/a", *library.resolve("notes/a"));

library.save("library.afs");
afs::catalog restored;
restored.load_file("library.afs");

scl2::bytearray bytes = restored.dump();
afs::catalog copy;
copy.load(bytes);

afs::save_json(copy, "library.afs.json");
auto imported = afs::load_json("library.afs.json", scl2::memory_limits::untrusted());
```

```json
{
  "format": "SCL2AFS",
  "version": 1,
  "files": [{"base64": "YWJj"}],
  "entries": [
    {"name": "notes/a", "file": 0},
    {"name": "recent/a", "file": 0}
  ]
}
```

两个虚拟路径的 `file` 都是 0，指向同一条文件记录。编号是当前快照的数组下标，编辑目录后可能变化。
同内容的独立记录仍然独立。磁盘记录写成 `{"path": "绝对路径"}`，只保存本机路径，不读取文件内容，
也不跟踪文件移动。内联记录在 JSON 中使用带填充的标准 Base64，在二进制中直接存字节。
虚拟路径使用正斜杠，最大深度 128。导入不会创建目录或访问记录中的磁盘文件。
读取外部提供的目录前，应用应先检查它引用的绝对路径是否允许访问。

### AFS v1

所有整数均为小端。文本为 32 位字节长度加 UTF-8 内容，不含结尾零。

| 顺序 | 字段 |
|---|---|
| 文件头 | 8 字节 `SCL2AFS\0`、32 位版本 1、64 位正文长度、4 字节正文 CRC32（沿用库的大端摘要顺序） |
| 正文开头 | 文件记录数、目录项数，各 32 位 |
| 文件记录 | 1 字节类型。0 后跟磁盘路径文本，1 后跟 64 位长度及内联字节 |
| 目录项 | 虚拟路径文本、32 位文件编号 |

`load` 从当前读游标消费一份快照，失败时回滚游标并保留原目录。`load_file` 要求整个文件恰好包含一份快照。
两种导入都拒绝悬空编号、孤立记录、重复路径及文件与目录冲突。默认按完整快照读入内存，处理外来数据时
可传 `memory_limits::untrusted()` 限制输入、内联字节、路径深度及节点等。JSON 解析还会受语法树限制。
保存会独占创建同目录的 `.tmp` 文件，写完并刷盘后替换目标。临时文件已存在时保存失败并保留它。
CRC32 用于发现损坏，不能证明来源可信。
