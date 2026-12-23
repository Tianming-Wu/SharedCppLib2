// logh 在 LOGH_AUTOSIGNATURE 下的测试。
//
// 这个宏会改变 logh::debug/info/warn/error/fatal 的签名（多一个 signature 参数），
// 所以必须在一个只属于它的编译单元里测。
//
// 覆盖：
//   - 签名解析函数 __plogh::function_name 的边界情况（跨编译器用合成字符串测）
//   - 自由函数 / 零参数 / 成员函数 / 模板 / lambda 的实际签名
//   - 格式化仍然正常（签名参数不该抢走占位符）

#define LOGH_AUTOSIGNATURE

#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <logh.hpp>

// 调用点放在具名命名空间里，签名才是可断言的稳定形式；匿名命名空间单独测一个（见 anonHelper）。
namespace sigtest {

void zeroArgs()
{
    logh_info("zeroArgs body");
}

void withArgs(int a, int b)
{
    logh_info("a={} b={}", a, b);
}

struct S
{
    void method(int x) { logh_warn("method {}", x); }
    bool operator<(const S&) const { logh_info("operator <"); return false; }
};

std::ostream& operator<<(std::ostream& os, const S&)
{
    logh_info("operator <<");
    return os;
}

template <typename T>
void tmpl(T v)
{
    logh_info("tmpl {}", v);
}

} // namespace sigtest

namespace {

void anonHelper()
{
    logh_info("anonymous namespace");
}

} // namespace

namespace {

int g_failed = 0;
int g_passed = 0;

void check(bool ok, const std::string& name, const std::string& detail = {})
{
    if (ok) {
        ++g_passed;
        std::printf("[PASS] %s\n", name.c_str());
    } else {
        ++g_failed;
        std::printf("[FAIL] %s%s%s\n", name.c_str(),
            detail.empty() ? "" : "\n  ", detail.c_str());
    }
}

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

struct ConsoleCapture
{
    std::ostringstream oss;
    std::streambuf* old = nullptr;

    ConsoleCapture() { old = std::cout.rdbuf(oss.rdbuf()); }
    ~ConsoleCapture() { std::cout.rdbuf(old); }

    std::string str()
    {
        std::cout.flush();
        return oss.str();
    }
};

// ---- 签名解析：用合成字符串，结果与编译器无关 -------------------------------

void testParser()
{
    struct Case { const char* signature; const char* expected; };

    const Case cases[] = {
        // MSVC 风格
        { "void __cdecl zeroArgs(void)",            "zeroArgs" },
        { "void __cdecl Foo::bar(int,char*)",       "Foo::bar" },
        { "void __cdecl ns::C<T>::f(void)",         "ns::C<T>::f" },
        // GCC / Clang 风格（零参数和 const 成员是这个解析器最容易踩的两处）
        { "void zeroArgs()",                        "zeroArgs" },
        { "int f() const",                          "f" },
        { "void Foo::bar(int)",                     "Foo::bar" },
        { "void tmpl<double>(double)",              "tmpl<double>" },
        { "unsigned int f(int)",                    "f" },
        // 调用运算符不能把 "operator" 当成函数名，也不能在 "operator()" 处断开
        { "bool Foo::operator()(int)",              "Foo::operator()" },
        { "Foo& Foo::operator=(const Foo&)",        "Foo::operator=" },
        { "auto lam::operator ()(void)",            "lam::operator ()" },
        // 名字里带 '<' 的运算符不能被当成模板实参的开头（MSVC 还会写成 "operator <"）
        { "bool Foo::operator<(const Foo&)",         "Foo::operator<" },
        { "bool Foo::operator<=(const Foo&)",        "Foo::operator<=" },
        { "std::ostream& operator<<(std::ostream&, int)", "operator<<" },
        { "bool __cdecl Foo::operator <(const struct Foo &) const", "Foo::operator <" },
        // 调用约定不算名字的一部分；匿名命名空间保留，并且按编译器的写法保留
        { "void __cdecl `anonymous-namespace'::anon(void)", "`anonymous-namespace'::anon" },
        { "void {anonymous}::anon()",                "{anonymous}::anon" },
        // 没有参数列表时原样返回
        { "no parens at all",                       "no parens at all" },
    };

    for (const Case& c : cases) {
        const std::string actual(::plogh::function_name(c.signature));
        check(actual == c.expected,
            std::string("parser / ") + c.signature,
            std::string("expected [") + c.expected + "] got [" + actual + "]");
    }
}

// ---- 实际调用点 -----------------------------------------------------------------

void testCallSites()
{
    std::string out;
    {
        ConsoleCapture cap;
        sigtest::zeroArgs();
        sigtest::withArgs(1, 2);
        sigtest::S{}.method(9);
        (void)(sigtest::S{} < sigtest::S{});
        std::ostringstream sink;
        sink << sigtest::S{};
        sigtest::tmpl(3.5);
        anonHelper();
        [] { logh_error("from lambda"); }();
        logh_fatal("direct {}", std::string_view("sv"));
        out = cap.str();
    }

    // 各编译器对零参数函数的描述不同，但修复之后都应该只剩函数名
    check(contains(out, "[sigtest::zeroArgs] zeroArgs body"), "signature / zero-arg function", out);
    check(contains(out, "[sigtest::withArgs] a=1 b=2"), "signature / function with args", out);
    check(contains(out, "[sigtest::S::method] method 9"), "signature / member function", out);
    // MSVC 把运算符写成 `operator <`，GCC / Clang 写成 `operator<`，两种都算对
    const bool less_ok = contains(out, "[sigtest::S::operator <] operator <")
        || contains(out, "[sigtest::S::operator<] operator <");
    check(less_ok, "signature / operator<", out);
    const bool shift_ok = contains(out, "[sigtest::operator <<] operator <<")
        || contains(out, "[sigtest::operator<<] operator <<");
    check(shift_ok, "signature / free operator<<", out);
    // GCC and Clang put template substitutions after the parameter list.
#ifdef _MSC_VER
    check(contains(out, "[sigtest::tmpl<double>] tmpl 3.5"), "signature / template", out);
#else
    check(contains(out, "[sigtest::tmpl] tmpl 3.5"), "signature / template", out);
#endif
    // 匿名命名空间保留，两种拼写都算对（MSVC / GCC）
    const bool anon_ok = contains(out, "[`anonymous-namespace'::anonHelper] anonymous namespace")
        || contains(out, "[{anonymous}::anonHelper] anonymous namespace");
    check(anon_ok, "signature / anonymous namespace", out);
    check(contains(out, "from lambda"), "signature / lambda still logs", out);
    check(contains(out, "[fatal]") == false, "signature / level tag is upper case", out);
    check(contains(out, "[FATAL] "), "signature / fatal level tag", out);

    // 签名后面必须还是那条正常的日志
    check(contains(out, "] direct sv"), "signature / formatting not stolen by signature", out);
}

void testDirectCallWithExplicitSignature()
{
    std::string out;
    {
        ConsoleCapture cap;
        // 自动签名下签名是第一个参数，所以显式传签名也放在第一个
        logh::info("signature-here", "explicit {}", 42);
        out = cap.str();
    }
    check(contains(out, "[INFO] ") && contains(out, "[signature-here] explicit 42"),
        "signature / explicit signature argument", out);
}

} // namespace

int main()
{
    testParser();
    testCallSites();
    testDirectCallWithExplicitSignature();

    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
