#include "latex.hpp"
#include <cassert>
#include <iostream>

using scl2::parse_latex;
using scl2::latex_printer;
using namespace scl2::sym;
using Q = scl2::num::rational64;
using S = symobject;

template<class E, class F> void fails(F f) {
    try { f(); assert(false); } catch (const E&) {}
}

int main() {
    context ctx;
    const auto x = S::variable("x");
    auto check = [&](const char* text, size_t degree, const char* expected, Q center = 0) {
        auto source = parse_latex(text);
        auto p = source.taylor(x, degree, center);
        std::cout << text << " -> " << latex_printer::render(p) << std::endl;
        assert(ctx.expand(p).structurally_equal(ctx.expand(parse_latex(expected))));
        assert(parse_latex(latex_printer::render(p)).run().structurally_equal(p));
    };
    check(R"(\sin(x))", 7, "x-x^3/6+x^5/120-x^7/5040");
    check(R"(\exp(x^2))", 6, "1+x^2+x^4/2+x^6/6");
    check(R"(\ln(1+x))", 4, "x-x^2/2+x^3/3-x^4/4");
    check(R"(\sqrt(1+x))", 4, "1+x/2-x^2/8+x^3/16-5x^4/128");
    check(R"(\tan(x))", 5, "x+x^3/3+2x^5/15");
    check(R"(\tanh(x))", 5, "x-x^3/3+2x^5/15");
    check(R"(\arcsin(x))", 5, "x+x^3/6+3x^5/40");
    check(R"(\arctan(x))", 5, "x-x^3/3+x^5/5");
    check(R"(\cosh(x)-\cos(x))", 6, "x^2+x^6/360");
    check(R"(\exp(\sin(x)))", 4, "1+x+x^2/2-x^4/8");
    check("1/x", 3, "1-(x-1)+(x-1)^2-(x-1)^3", 1);
    check("x^{-2}", 2, "4-16(x-1/2)+48(x-1/2)^2", Q(1,2));
    check(R"(\sqrt(x))", 2, "2+(x-4)/4-(x-4)^2/64", 4);
    check(R"(\sin(x)/(1-x))", 4, "x+x^2+5x^3/6+5x^4/6");
    check("x^{1000000}", 5, "0");
    check("1/(1-x)", 0, "1");
    check(R"(\ln(x))", 3, "(x-1)-(x-1)^2/2+(x-1)^3/3", 1);

    for (auto text : {R"(\sin(2x))", R"(\cos(x))", R"(\exp(x))", R"(\sinh(x))"}) {
        auto d = parse_latex(text);
        auto c = ctx.taylor_coefficients(d, x, 8);
        Q factorial = 1;
        for (size_t i = 0; i < c.size(); ++i) {
            assert(d.substitute(x, 0).run().exact_value() == c[i] * factorial);
            d = d.diff(x);
            factorial = factorial * Q(i+1);
        }
    }
    ctx.define_function("f", {x}, parse_latex(R"(\sin(x^2))"));
    assert(ctx.taylor(S::function("f", {x}), x, 5).structurally_equal(S::power(x, 2)));
    for (auto text : {"x/x", "1/x", "x^0", "x^x", "x+y", R"(\sqrt(x))", R"(\ln(x))"})
        fails<std::domain_error>([&] { parse_latex(text).taylor(x, 4); });
    fails<std::domain_error>([&] { parse_latex(R"(\exp(x))").taylor(x, 4, 1); });
    fails<std::invalid_argument>([&] { x.taylor(1, 3); });
    fails<std::overflow_error>([&] { parse_latex(R"(\exp(x))").taylor(x, 21); });
    fails<std::length_error>([&] { x.taylor(x, SIZE_MAX); });
    context positive;
    positive.assume_positive("x");
    fails<std::domain_error>([&] { positive.taylor(x/x, x, 2); });
    ctx.config.max_terms = 4;
    fails<std::length_error>([&] { ctx.taylor(x, x, 4); });
    ctx.config.max_products = 5;
    fails<std::length_error>([&] { ctx.taylor(x*x, x, 3); });
}
