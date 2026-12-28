#include "translation.hpp"
#include <cassert>
#include <thread>

using namespace scl2::i18n;
using namespace scl2::i18n::literals;

constexpr Entry en[] = {
#include "lang/en-US.lang"
    {"demo.empty", L"Default"},
};
constexpr Entry zh[] = {
#include "lang/zh-CN.lang"
    {"demo.empty", L""},
};
constexpr Entry duplicates[] = {{"a", L"x"}, {"a", L"y"}};
static_assert(unique_ids(en) && unique_ids(zh) && !unique_ids(duplicates));
static_assert(en[2].value.size() == 20);
static_assert(translation_id("hello") == 0xa430d84680aabd0bULL);

struct Date {
    int month, day;
};
std::wstring format_argument(const Date& date, std::string_view locale)
{
    const auto m = std::to_wstring(date.month), d = std::to_wstring(date.day);
    return locale == "zh-CN" ? m + L"月" + d + L"日" : m + L"/" + d;
}

int main()
{
    Translator t;
    assert(t.add_language("en-US", en));
    assert(t.add_language("zh-CN", zh));
    assert(default_translator().add_language("en-US", en));
    const auto event = "demo.event"_tr("demo.title"_tr, Date{12, 3});
    const auto english = t.snapshot();
    assert(t.tr(event) == L"Calendar on 12/3");
    t.set_language("zh-CN");
    assert(t.tr(event) == L"12月3日的日历");
    assert(tr("demo.title") == L"Calendar");
    assert(t.tr("demo.empty").empty());
    assert(t.tr("demo.days"_tr[2]) == L"以后");
    assert(t.tr("demo.days"_tr[3]) == L"demo.days");
    assert(t.tr("demo.days", 0) == L"今天");
    assert(t.tr("missing") == L"missing");
    t.set_locale("en-US");
    assert(t.tr(event) == L"12/3的日历");
    t.set_locale({});
    assert(english.tr(event) == L"Calendar on 12/3");

    std::wstring input = L"{1}";
    const auto bound = Message(std::string("demo.format"))(std::wstring_view(input), 23);
    input.clear();
    assert(t.tr(bound) == L"{23} {1} 23");
    assert(t.tr("demo.event"_tr("A")) == L"{1}的A");
    assert(t.tr("demo.event"_tr(u8"测试")) == L"{1}的测试");

    auto prior = t.snapshot();
    assert(t.load_lang("zh-CN", "\xef\xbb\xbf" R"lang(
        /* note */ { "demo.days", L"{0}\0" L"2\n\u4E2D\U0001F642" }, // list
        { "demo.title", L"New" }
    )lang"));
    assert(t.tr("demo.days"_tr[0]("a")) == L"a");
    assert(t.tr("demo.days"_tr[1]) == L"2\n中\U0001F642");
    assert(t.tr("demo.days"_tr[2]) == L"Later");
    assert(t.tr(event) == L"New on 12月3日");
    assert(prior.tr(event) == L"12月3日的日历");
    assert(!t.add_language("zh-CN", duplicates));
    for (auto bad : {R"({"a", L"{"})", R"({"a", L"}"})", R"({"a", L"\01"})",
                     R"({"a", L"\uD800"})", R"({"a", L"\U00110000"})", R"({"a..b", L"x"})",
                     R"({"a", L"{18446744073709551616}"})", "/*", "#include \"other\"",
                     "\xff", "\xc0\x80", "\xe0\x80\x80", "\xf0\x90"}) {
        assert(!t.load_lang("zh-CN", bad));
    }
    auto duplicate = t.load_lang("zh-CN", "{\"a\", L\"a\"},\n{\"a\", L\"b\"}");
    assert(!duplicate && duplicate.error().line == 2);
    auto corrupt = t.load_lang("zh-CN", "// first line\n\xff");
    assert(!corrupt && corrupt.error().line == 2);
    assert(t.tr("demo.title") == L"New");
    assert(t.add_language("zh-CN", zh));
    std::thread writer([&] {
        for (int i = 0; i < 2000; ++i)
            t.set_language(i % 2 ? "en-US" : "zh-CN");
    });
    for (int i = 0; i < 2000; ++i) {
        auto result = t.tr(event);
        assert(result == L"Calendar on 12/3" || result == L"12月3日的日历");
    }
    writer.join();
}
