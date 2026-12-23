#include "latex.hpp"

#include <cassert>
#include <iostream>

using S = scl2::sym::symobject;
using scl2::sym::context;
using scl2::parse_latex;
using scl2::latex_printer;

static void check(std::string_view input, std::string_view expected) {
    const auto x = S::variable("x");
    const auto source = parse_latex(input);
    const auto result = source.diff(x);
    const auto target = parse_latex(expected).run();
    if (!result.structurally_equal(target))
        std::cerr << input << " -> " << latex_printer::render(result)
                  << " expected " << latex_printer::render(target) << '\n';
    assert(result.structurally_equal(target));
    assert(result.structurally_equal(result.run()));
    assert(result.structurally_equal(parse_latex(latex_printer::render(result)).run()));
    assert(source.structurally_equal(parse_latex(input)));
}

template<class E, class F>
void fails(F f) {
    try { f(); assert(false); } catch (const E&) {}
}

int main() {
    check("42", "0");
    check("x_1+x", "1");
    check("xy+yx", "2y");
    check("3x^3+2x+1", "9x^2+2");
    check("x/3", "1/3");
    check("x^{-3}", "-3x^{-4}");
    check("x/(x+1)", "1/(1+x)^2");
    check("(2x+3)^2", "4(3+2x)");
    check("x^y", "yx^{y-1}");
    check("x^x", R"(x^x(1+\ln(x)))");
    check("2^x", R"(2^x\ln(2))");
    check(R"(\sin(x^2))", R"(2x\cos(x^2))");
    check(R"(\sin^2(x))", R"(2\sin(x)\cos(x))");
    check(R"(\exp(x)\sin(x))", R"(\exp(x)\sin(x)+\exp(x)\cos(x))");
    check(R"(\frac{\sin(x)}{x})", R"((x\cos(x)-\sin(x))/x^2)");
    check(R"(\ln(\sin(x)))", R"(\cos(x)/\sin(x))");
    check(R"(\sqrt{x})", R"(1/(2\sqrt{x}))");
    check(R"(\log_2(x))", R"(1/(x\ln(2)))");
    check(R"(\log(x,2))", R"(1/(x\ln(2)))");
    check(R"(\tan(x))", R"(1/\cos(x)^2)");
    check(R"(\arcsin(x))", R"(1/\sqrt{1-x^2})");
    check(R"(\arctan(x))", R"(1/(1+x^2))");
    check(R"(\cosh(x))", R"(\sinh(x))");
    check(R"(\operatorname{f}(x^2))", R"(2x\operatorname{f}'(x^2))");
    check(R"(\operatorname{f}(x,x^2))",
          R"(\partial_{1}\operatorname{f}(x,x^2)+2x\partial_{2}\operatorname{f}(x,x^2))");

    const auto x = S::variable("x"), y = S::variable("y");
    auto fx = S::function("f", {x});
    assert(fx.diff(x).diff(x).structurally_equal(parse_latex(R"(\operatorname{f}''(x))")));
    assert(fx.diff(y).exact_value() == 0);
    auto fxy = S::function("f", {x, y});
    auto mixed = fxy.diff(y).diff(x);
    assert(mixed.structurally_equal(S::partial(fxy, {1, 0})));
    assert(latex_printer::render(mixed) == R"(\partial_{1}\partial_{2}\operatorname{f}(x, y))");
    assert(parse_latex(latex_printer::render(mixed)).structurally_equal(mixed));
    assert(!mixed.structurally_equal(fxy.diff(x).diff(y)));
    const auto cubic = S::power(x, 3);
    assert(cubic.diff(x).diff(x).diff(x).exact_value() == 6);
    assert(S::complex(x, x).diff(x).structurally_equal(S::complex(1, 1)));
    assert(S::variable("x", 1).diff(S::variable("x", 1)).exact_value() == 1);

    context a, b;
    a.register_function("f", 1, [](std::span<const S> args, size_t i) {
        assert(i == 0);
        return S(2) * args.front();
    });
    b.register_function("f", 1, [](std::span<const S>, size_t) { return S(7); });
    assert(a.differentiate(fx, x).structurally_equal(parse_latex("2x")));
    assert(b.differentiate(fx, x).exact_value() == 7);
    assert(fx.diff(x).symtype() == sym::type::derivative);
    a.register_function("g", 2, [](std::span<const S> args, size_t i) { return args[1 - i]; });
    assert(a.differentiate(a.function("g", {x, x}), x).structurally_equal(parse_latex("2x")));
    assert(a.differentiate(a.function("g", {x, y}), x).structurally_equal(y));
    auto shared = a.function("f", {x});
    auto composed = a.function("g", {shared, shared});
    assert(a.differentiate(composed, x).structurally_equal(
        parse_latex(R"(2x\operatorname{f}(x)+2x\operatorname{f}(x))").run()));

    auto root = parse_latex(R"(\sqrt{x^2})");
    a.assume_positive("x");
    assert(a.differentiate(root, x).exact_value() == 1);
    auto binder = parse_latex(R"(\sum_{x=1}^3 x)");
    assert(binder.diff(x).symtype() == sym::type::derivative);
    assert(!binder.diff(x).structurally_equal(binder.diff(y)));
    fails<std::invalid_argument>([&] { a.function("f", {x,y}); });
    fails<std::invalid_argument>([&] { a.differentiate(fxy, x); });
    fails<std::invalid_argument>([&] { x.diff(x + 1); });
    fails<std::invalid_argument>([&] { S{}.diff(x); });
    fails<std::invalid_argument>([&] { a.register_function("f", 2, [](auto, auto) { return S(0); }); });
    fails<std::invalid_argument>([&] { a.register_function("cos", 1, [](auto, auto) { return S(0); }); });
    fails<std::out_of_range>([&] { S::partial(fx, {1}); });
    a.config.max_depth = 1;
    fails<std::runtime_error>([&] { a.differentiate(composed, x); });
}
