# translation - 翻译模块

+ 名称: translation
+ 命名空间: `scl2::i18n`
+ 文档版本: `0.1.0`

## CMake 配置信息

| 项目 | 值 |
|---------|---------|
| 命名空间 | `SharedCppLib2` |
| 库名称 | `translation` |

包含方式:
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(target SharedCppLib2::translation)
```

```cpp
#include <SharedCppLib2/translation.hpp>
```

## 描述

`translation` 支持内嵌和运行时加载的 `.lang` 词表、语言切换及延迟格式化。它与原有 [JSON i18n](i18n.md) 的语言设置相互独立。

### 独立导入

将 `include/translation.hpp`、`src/translation_internal.hpp`、`src/translation.cpp` 和 `src/translation_lang.cpp` 复制到同一目录，使用 C++23 编译两个源文件。MSVC 建议启用 `/utf-8`。只有使用资源包适配器时才需要额外引入 `resourced`。

## 直接内嵌

把[示例词表](../../test/lang/)放在源码旁的 `lang/`。编译器直接包含词表，发布时只需程序本身。仅对受信任的源码使用 `#include`。

```cpp
#include "translation.hpp"
#include <cassert>

using namespace scl2::i18n;
using namespace scl2::i18n::literals;

constexpr Entry en[] = {
#include "lang/en-US.lang"
};
constexpr Entry zh[] = {
#include "lang/zh-CN.lang"
};
static_assert(unique_ids(en) && unique_ids(zh));

int main()
{
    Translator t;
    if (!t.add_language("en-US", en) || !t.add_language("zh-CN", zh))
        return 1;

    auto event = "demo.event"_tr("demo.title"_tr, 2026);
    assert(t.tr(event) == L"Calendar on 2026");
    t.set_language("zh-CN");
    assert(t.tr(event) == L"2026的日历");
    assert(t.tr("demo.days"_tr[1]) == L"明天");
}
```

`default_translator()` 提供按需创建的默认实例，自由函数 `tr("demo.title")` 从这里取词。每个 `Translator` 独立管理语言和地区。用 `Translator{"fr-FR"}` 可指定其他初始语言和回退语言。语言标签精确匹配，找不到键或列表下标时依次尝试当前语言、回退语言，最后返回键名。空译文有效。

`tr()` 返回 `std::wstring`。需要切换语言时保留键或消息，再调用一次 `tr()`。动态键用 `Message(name, index)(args...)`。要让一批输出使用同一组词表和地区，先保存 `auto s = t.snapshot()`，再调用 `s.tr(...)`。切换语言和替换词表不会改变已有快照。

## 词表和参数

UTF-8 文件由若干行 `{ "demo.event", L"{1}的{0}" },` 组成。键使用 ASCII 字母、数字、下划线、连字符和点，点分段不能为空。采用 64 位 FNV-1a，`unique_ids` 可以在编译期检查重复和碰撞。运行时注册也会检查，查找时还会比对原键名。

- 用 `\0` 分隔列表，下标从 0 开始。下一项以八进制数字开头时写作 `L"第一项\0" L"2"`。支持相邻宽字面量、行注释、块注释和 Unicode 转义。
- `{0}` 等占位符可重排、重复，缺参时保留原占位符。用 `{{` 和 `}}` 输出花括号。字符串按值保存，窄字符串按 UTF-8 解释。不会再次解析插入的文本，嵌套翻译请显式传入键或消息。
- 自定义类型在其命名空间提供 `std::wstring format_argument(const Date&, std::string_view locale)`。消息保存对象，渲染时调用格式化函数。默认地区跟随语言，`set_locale("en-GB")` 可单独指定，空字符串恢复跟随。日期和数字的本地化规则由应用提供。见[完整示例](../../test/translation_test.cpp)。

## 运行时加载和打包

`t.load_lang("zh-CN", utf8)` 接受 UTF-8 文本或字节 span，按数据解析。注册和加载都返回 `std::expected<void, Error>`。失败时查看 `error().reason` 和 `error().line`（0 表示无行号），旧表继续生效。成功会替换该语言整张表，输入缓冲区可以释放。

以下两条命令任选其一，分别生成可随应用编译的源码和独立包。工具在开发机运行，输出放在输入目录之外。打包原样保存文件，解析在加载时进行。可在打包前用 Micula 的 `micula-tr check lang/en-US.lang lang/zh-CN.lang` 检查跨语言的键、列表和参数。

```sh
resgen lang languages.hpp languages.cpp languages
resgen --pack languages.pack lang
```

使用资源包时额外链接 `SharedCppLib2::resourced`。第一种方式把生成的 `languages.cpp` 编进程序。

```cpp
#include "translation_resources.hpp"
#include "languages.hpp"

bool install_chinese(scl2::i18n::Translator& t)
{
    auto pack = scl2::ResourceView::parse(languages::resources());
    return pack && scl2::i18n::load_resource(t, *pack, "zh-CN");
}
```

第二种方式使用二进制输入流和 `scl2::ResourcePack::load`，再调用相同的 `load_resource`。默认查找 `<语言标签>.lang`，第四个参数可以指定包内路径。见[两种方式的测试](../../test/translation_pack_test.cpp)。
