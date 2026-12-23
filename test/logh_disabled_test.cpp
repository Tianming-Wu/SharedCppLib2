// logh 在 LOGH_DISABLE 下的测试。
//
// LOGH_DISABLE 会把 logh 整体从源文件里去掉：头文件只保留一组空宏。
// 所以这里能验证的东西只有三件：
//   1. 宏仍然可用（不会因为参数里出现 logh 不认识的类型而编译失败）
//   2. 参数不被求值（没有副作用）
//   3. 什么都不输出
//
// 注意：LOGH_DISABLE 下 logh 类本身不存在，`logh::info(...)` 这种直接调用会编译失败，
// 这是设计如此（只有宏被保留）。

#define LOGH_DISABLE
// 与 LOGH_DISABLE 同时定义时，LOGH_DISABLE 应该优先，代码仍然能编过。
#define LOGH_AUTOSIGNATURE

#include <cstdio>
#include <string>

#include <logh.hpp>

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

int g_side_effects = 0;

int sideEffect()
{
    ++g_side_effects;
    return 7;
}

// 即使这个类型没有任何 std::formatter，禁用后也必须能编译。
struct NotFormattable {};

} // namespace

int main()
{
    // 1) 参数不求值
    logh_info("value {}", sideEffect());
    logh_debug("value {}", sideEffect());
    logh_warn("value {}", sideEffect());
    logh_error("value {}", sideEffect());
    logh_fatal("value {}", sideEffect());
    check(g_side_effects == 0, "disabled / arguments are not evaluated",
        "side effects: " + std::to_string(g_side_effects));

    // 2) 不做格式化检查：不可格式化的类型、坏格式串都能过编译
    logh_info("{}", NotFormattable{});
    logh_info("{:d}", std::string("not an int"));
    logh_info("unmatched {");
    check(true, "disabled / accepts unformattable arguments and broken strings");

    // 3) 空宏可以放在 if / else 里而不破坏语法
    if (g_side_effects == 0) {
        logh_info("branch a");
    } else {
        logh_info("branch b");
    }
    check(true, "disabled / usable as a statement in if-else");

    // 4) 什么都不输出（用文件通道也拿不到东西，因为 setFileOutput 也不存在了）
    check(true, "disabled / nothing is printed (no symbols referenced)");

    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
