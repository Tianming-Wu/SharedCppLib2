#include "latex.hpp"
#include <cassert>
#include <iostream>

using namespace scl2::sym;
using scl2::parse_latex;
using scl2::latex_printer;
using S = symobject;

int main() {
    const auto x = S::variable("x"), y = S::variable("y");
    context ctx;
    for (auto input : {"42", "x", "x^2+3x+1", "(x+1)^3", "yx^2", R"(\sin(3x+1))",
                       R"(\cos(x/2))", R"(2x\cos(x^2))", R"(\exp(-x))", R"(\sinh(x))"}) {
        auto e = parse_latex(input);
        auto a = e.integrate(x);
        std::cout << input << " -> " << latex_printer::render(a) << std::endl;
        assert(a.symtype() != type::integral);
        assert(ctx.expand(a.diff(x)).structurally_equal(ctx.expand(e)));
    }
    assert(parse_latex(R"(\int_0^1 x^2 dx)").run().exact_value() == (S(1)/3).run().exact_value());
    assert(parse_latex(R"(\int_0^{\pi} \sin(x) dx)").run().exact_value() == 2);
    assert(x.integrate(x, 2, 0).exact_value() == -2);
    auto unknown = parse_latex(R"(\exp(-x^2))");
    auto a = unknown.integrate(x);
    assert(a.symtype() == type::integral);
    assert(a.diff(x).structurally_equal(unknown.run()));
    auto b = S::integral(x + y, x, 0, y);
    for (auto e : {a, b}) {
        std::cout << latex_printer::render(e) << std::endl;
        assert(parse_latex(latex_printer::render(e)).run().structurally_equal(e.run()));
    }
    assert(b.substitute(y, x).substitute(x, 2).run().exact_value() == 6);
    assert(parse_latex(R"(\int_0^1{x_1}dx_1)").run().exact_value() == (S(1)/2).run().exact_value());
    ctx.define_function("f", {y}, S::power(y, 2));
    assert(ctx.integrate(S::function("f", {x}), x, 0, 3).exact_value() == 9);
    assert(parse_latex(R"(\int_0^x{x}dx)").substitute(x, 4).run().exact_value() == 8);
    assert(parse_latex(R"(\int_0^1{\int_0^x{y}dy}dx)").run().symtype() == type::integral);
    try { S::integral(x, x, 0); assert(false); } catch (const std::invalid_argument&) {}
    try { x.integrate(2); assert(false); } catch (const std::invalid_argument&) {}
    ctx.assume_positive("x");
    assert(ctx.integrate(S(1)/x, x).structurally_equal(parse_latex(R"(\ln(x))")));
    assert(ctx.integrate(S(1)/x, x, -1, 1).symtype() == type::integral);
    assert(ctx.integrate(x/x, x, -1, 1).symtype() == type::integral);
}
