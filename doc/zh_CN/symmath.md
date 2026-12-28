# symmath 符号数学

实验性 C++23 标量表达式模块。示例使用 LaTeX 子集输入，计算过程中可以保留分数、根式和未求值的函数。只使用表达式接口时可直接包含 `symmath.hpp`。矩阵接口位于 `tensor.hpp`，从旧版迁移时请更新 `math.hpp` 的引用。

## 快速开始

将仓库作为子目录引入已有的 CMake 工程，将下面的 `app` 替换为自己的可执行目标。独立的 Micula 渲染示例不参与此构建。

```cmake
add_subdirectory(SharedCppLib2)
target_link_libraries(app PRIVATE symmath)
```

```cpp
#include "latex.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace scl2;
    using S = sym::symobject;
    const auto x = S::variable("x");
    sym::context ctx;

    auto f = parse_latex(R"(\sin(x^2))");
    std::cout << latex_printer::render(f.diff(x)) << '\n';
    auto area = parse_latex(R"(\int_0^1{x^2}dx)").run();
    assert(area.exact_value() == num::rational64(1, 3));

    auto q = ctx.cancel(parse_latex("(x^2-1)/(x-1)"), x);
    assert(q.at(2) == 3);
    assert(!q.nonzero.empty());

    ctx.assume_real("x");
    auto F = ctx.integrate(S(1)/x, x);
    std::cout << latex_printer::render(F) << '\n';

    auto p = parse_latex(R"(\ln(x))").taylor(x, 3, 1);
    std::cout << latex_printer::render(p) << '\n';
}
```

第一行输出对应 \(2x\cos(x^2)\)，第二行对应 \(\ln|x|\)。最后一行是 \(\ln x\) 在 1 处截至三次的泰勒多项式。

## 表达式与上下文

- `parse_latex` 只构造表达式。C++ 原始字符串可直接写 LaTeX 反斜杠。多项式积分的被积式建议用花括号分组，并显式写出微分变量。
- `e.run()` 按默认规则化简。需要假设或自定义函数时，持续使用同一个 `context` 的 `simplify`、`differentiate`、`integrate` 等方法。假设按无下标的变量名设置。
- `e.substitute(x, value)` 返回替换后的表达式。定积分的变量只在被积式中绑定，必要时会自动改名。未求值的不定积分不支持直接替换积分变量。
- `structurally_equal` 比较结构。检查有理式恒等关系时可以对两式之差调用 `cancel` 并检查分子，同时单独核对定义域。

## 常用操作

| 调用 | 结果与边界 |
|---|---|
| `ctx.expand(e)`、`ctx.collect(e,x)` | 展开乘积或按 x 的幂收集系数。展开受项数与运算量限制 |
| `ctx.coefficients(e,x)` | 按次数降序的稀疏多项式系数，零多项式对应空表 |
| `ctx.cancel(e,x)`、`ctx.together(e,x)` | 约分或通分。用 `at` 检查原式定义域，单取 `expression()` 会丢失附加条件 |
| `ctx.apart(e,x)` | 提取有理线性因子对应的部分分式，未拆分部分保留在 `remainder` |
| `ctx.solve_real(e,x)` | 求实根。先看 `kind`，未解决部分见 `residual`，同时检查 `nonzero` 与 `positive_only` |
| `ctx.integrate(e,x)` | 给出一个原函数，省略任意常数。未识别的积分保留为 `type::integral` |
| `ctx.integrate(e,x,a,b)` | 能验证适用条件时代入上下限。无法排除奇点时保留积分，未实现广义积分 |
| `ctx.taylor(e,x,n,a)` | 以有理数 a 为中心，保留至 n 次。默认 a 为 0。返回多项式，不包含余项估计 |
| `ctx.taylor_coefficients(e,x,n,a)` | 按 \((x-a)^k\) 的 k 升序返回 n+1 个有理数，包括零系数 |

## 精度与限制

当前使用 `int64_t` 和约分后的 `rational64`，未接入任意精度后端。以文本输入精确小数，避免先通过机器浮点数舍入。`exact_value()` 仅提取可表示的有理常数，根式等符号对象仍可保留精确含义。

泰勒展开要求支持的中间级数也能用有理系数表示。例如可以在 0 处展开 exp(x)，在 1 处展开 ln(x)。不支持的表达式和奇异展开点会抛出 `std::domain_error`，定宽系数溢出会抛出 `std::overflow_error`。可通过 `ctx.config.max_depth`、`max_terms` 和 `max_products` 限制计算量。

更多可执行示例见 [代数](../../test/algebra_test.cpp)、[有理式](../../test/ratios_test.cpp)、[求导](../../test/calculus_test.cpp)、[积分](../../test/integration_test.cpp) 和 [泰勒展开](../../test/taylor_test.cpp)。在仓库根目录用 `-DBUILD_TESTING=ON` 启用测试。
