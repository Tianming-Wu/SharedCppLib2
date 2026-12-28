# translation - Translation Module

+ Name: translation
+ Namespace: `scl2::i18n`
+ Document Version: `0.1.0`

## CMake Info

| Item | Value |
|---------|---------|
| Namespace | `SharedCppLib2` |
| Library | `translation` |

Include usage:
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(target SharedCppLib2::translation)
```

```cpp
#include <SharedCppLib2/translation.hpp>
```

## Description

`translation` supports embedded and runtime-loaded `.lang` catalogs, language switching and deferred formatting. The existing [JSON i18n](i18n.md) singleton has its own language settings.

### Standalone Import

Copy `include/translation.hpp`, `src/translation_internal.hpp`, `src/translation.cpp` and `src/translation_lang.cpp` into one directory. Compile both source files with C++23. Use `/utf-8` on MSVC. Only the optional resource pack adapter requires `resourced`.

## Embed catalogs directly

Put the [sample catalogs](../test/lang/) under `lang/` next to your source. Only include trusted files as C++ source. No generator or external language directory is needed at runtime.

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

The free function `tr("demo.title")` uses the lazily created `default_translator()`. Each translator owns its settings. Pass a tag such as `Translator{"fr-FR"}` to change the initial and fallback language. Tags match exactly. A missing key or list index falls back to the base language and then to the key itself. An empty translation is a valid result.

`tr()` returns a `std::wstring`. Keep the key or message and render it again after switching languages. Use `Message(name, index)(args...)` for a dynamic key. For consistent output across multiple calls, save `auto s = t.snapshot()` and use `s.tr(...)`. Language switches and catalog replacements leave existing snapshots intact.

## Catalog syntax and arguments

Each UTF-8 entry looks like `{ "demo.event", L"{0} on {1}" },`. Keys allow ASCII letters, digits, underscores, hyphens and dots with no empty segments. IDs use 64-bit FNV-1a. Use `unique_ids` for compile-time duplicate and collision checks. Registration also checks both and lookups verify the original key.

- Separate list items with `\0`. Indices start at zero. Split adjacent wide literals before an octal digit, as in `L"First\0" L"2"`. Line comments, block comments and Unicode escapes are supported.
- Repeat or reorder `{0}` and other positional slots. Missing arguments leave their slots visible. Escape braces with `{{` and `}}`. String arguments are copied and narrow strings use UTF-8. Inserted text is never parsed again. Pass keys or messages for nested translations.
- For a custom type, define `std::wstring format_argument(const Date&, std::string_view locale)` in its namespace. Messages retain the object until rendering. The locale follows the language unless overridden by `set_locale("en-GB")`. Pass an empty string to follow the language again. Applications supply localized date and number rules. See the [runtime test](../test/translation_test.cpp).

## Loading and packaging

`t.load_lang("zh-CN", utf8)` parses a UTF-8 string view or byte span as data. Loading and registration return `std::expected<void, Error>`. On failure, inspect `error().reason` and `error().line` (zero if unavailable). The previous catalog stays active. Success replaces the entire language and allows the input buffer to be released.

Run either command on the host, with output outside the input directory. The first emits embeddable C++ and the second creates a standalone pack. Files are packed verbatim and validated on load. Optionally run Micula's `micula-tr check lang/en-US.lang lang/zh-CN.lang` first to compare keys, list slots and parameters.

```sh
resgen lang languages.hpp languages.cpp languages
resgen --pack languages.pack lang
```

For packs, also link `SharedCppLib2::resourced`. Compile the generated `languages.cpp` with your application for the first approach.

```cpp
#include "translation_resources.hpp"
#include "languages.hpp"

bool install_chinese(scl2::i18n::Translator& t)
{
    auto pack = scl2::ResourceView::parse(languages::resources());
    return pack && scl2::i18n::load_resource(t, *pack, "zh-CN");
}
```

For a file, use `scl2::ResourcePack::load` with a binary input stream and call the same `load_resource` helper. It looks for `<tag>.lang` by default. Supply a fourth argument for a custom path inside the pack. See the [end-to-end test](../test/translation_pack_test.cpp).
