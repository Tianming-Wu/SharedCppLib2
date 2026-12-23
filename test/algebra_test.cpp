#include "latex.hpp"

#include <cassert>
#include <random>

using scl2::parse_latex;
using scl2::latex_printer;
using S = scl2::sym::symobject;
using Q = scl2::num::rational64;
using scl2::sym::context;

template<class E, class F>
static void fails(F f) {
    try { f(); assert(false); } catch (const E&) {}
}

static void expansion(std::string_view source, std::string_view expected) {
    const auto original = parse_latex(source);
    const auto result = original.expand();
    assert(result.run().structurally_equal(parse_latex(expected).run()));
    assert(result.structurally_equal(result.expand()));
    assert(original.structurally_equal(parse_latex(source)));
    assert(result.run().structurally_equal(parse_latex(latex_printer::render(result)).run()));
}

int main() {
    const auto x = S::variable("x"), y = S::variable("y");
    context ctx;
    auto cubic = parse_latex("(x+1)^3");
    assert(cubic.run().symtype() == sym::type::power);
    assert(latex_printer::render(cubic.expand()) == "{x}^{3} + 3{x}^{2} + 3x + 1");
    expansion("(x+1)^3", "x^3+3x^2+3x+1");
    expansion("(x-1)(x+1)", "x^2-1");
    expansion("(x+1/2)^3", "x^3+3x^2/2+3x/4+1/8");
    expansion("(x+y)^2-(x-y)^2", "4xy");
    expansion("(x+y)^3", "x^3+3x^2y+3xy^2+y^3");
    expansion("(2x^2y)^3", "8x^6y^3");
    expansion("((x+1)^2)^2", "x^4+4x^3+6x^2+4x+1");
    expansion(R"((\sin(x)+1)^2)", R"(\sin(x)^2+2\sin(x)+1)");
    expansion("(x+y)^{-2}", "(x+y)^{-2}");
    expansion(R"(\sqrt{x+1})", R"(\sqrt{x+1})");
    expansion("0*(1/x)", "0*(1/x)");
    const auto grouped = parse_latex("ax+bx+cx^2+1").collect(x);
    assert(latex_printer::render(grouped) == "c{x}^{2} + (a + b)x + 1");
    assert(grouped.collect(x).structurally_equal(grouped));
    auto p = ctx.coefficients(parse_latex(R"(\sin(y)x+x\cos(y)+x^3/2)"), x);
    assert(p.size() == 2 && p.at(3).exact_value() == Q(1,2));
    assert(p.at(1).structurally_equal(parse_latex(R"(\sin(y)+\cos(y))").run()));
    assert(ctx.coefficients(x - x, x).empty());
    assert(ctx.coefficients(S(7), x).at(0).exact_value() == 7);
    assert(ctx.coefficients(parse_latex("x^{1000000}+1"), x).size() == 2);
    assert(ctx.coefficients(parse_latex("x_1+x"), x).at(0).structurally_equal(S::variable("x",1)));
    assert(ctx.coefficients(parse_latex("(x+1)/y"), x).at(1).structurally_equal(S(1)/y));
    assert(ctx.coefficients(parse_latex("(y+1)^{1000000}x"), x).size() == 1);
    ctx.define_function("f", {y}, S::power(y + 1, 3));
    auto f = ctx.function("f", {x});
    assert(ctx.expand(f).structurally_equal(cubic.expand()));
    assert(ctx.coefficients(f, x).at(2).exact_value() == 3);
    assert(ctx.expand(ctx.differentiate(f, x)).run().structurally_equal(cubic.expand().diff(x)));

    auto [q, r] = ctx.divmod(parse_latex("x^3+2x+1"), x - 1, x);
    assert(q.run().structurally_equal(parse_latex("x^2+x+3").run()));
    assert(r.exact_value() == 4);
    auto exact = ctx.divmod(parse_latex("x^2-1"), parse_latex("2x-2"), x);
    assert(exact.quotient.run().structurally_equal(parse_latex("x/2+1/2").run()));
    assert(exact.remainder.exact_value() == 0);
    assert(ctx.divmod(x, x*x, x).remainder.structurally_equal(x));
    assert(ctx.divmod(0, x, x).quotient.exact_value() == 0);
    fails<std::domain_error>([&] { ctx.divmod(x, x - x, x); });
    fails<std::domain_error>([&] { ctx.divmod(x, x + y, x); });
    fails<std::invalid_argument>([&] { x.collect(x + 1); });
    for (auto text : {"1/x","x/x","x^y","2^x",R"(\sin(x))",R"(\sqrt{x})","x^{-1}"})
        fails<std::domain_error>([&] { parse_latex(text).collect(x); });
    fails<std::overflow_error>([&] { S::power(S::power(x, INT64_MAX), 2).collect(x); });

    auto gcd = ctx.polynomial_gcd(parse_latex("2x^3-2x"), parse_latex("3x^2-3"), x);
    assert(gcd.run().structurally_equal(parse_latex("x^2-1").run()));
    assert(ctx.polynomial_gcd(x + 1, x - 1, x).exact_value() == 1);
    assert(ctx.polynomial_gcd(0, 0, x).exact_value() == 0);
    assert(ctx.polynomial_gcd(0, parse_latex("-x/2-1"), x).run().structurally_equal((x+2).run()));
    assert(ctx.polynomial_gcd(cubic, cubic.diff(x), x).expand().structurally_equal(
        S::power(x+1, 2).expand()));
    fails<std::domain_error>([&] { ctx.polynomial_gcd(x, y, x); });
    auto restricted = parse_latex("0*(1/y)*x").collect(x);
    fails<std::domain_error>([&] { restricted.substitute(y, 0).run(); });

    std::mt19937 random(12345);
    std::uniform_int_distribution<int> value(-3, 3);
    for (int trial = 0; trial < 100; ++trial) {
        auto a = S::power(x + value(random), 4) + x * value(random) + value(random);
        auto b = S::power(x, 2) + x * value(random) + value(random);
        auto [quotient, remainder] = ctx.divmod(a, b, x);
        auto rem = ctx.coefficients(remainder, x);
        assert(rem.empty() || rem.begin()->first < 2);
        assert((quotient * b + remainder).expand().structurally_equal(a.expand()));
        int point = value(random);
        assert(ctx.evaluate(a, {{x,point}}).exact_value() ==
               ctx.evaluate(a.collect(x), {{x,point}}).exact_value());
    }

    ctx.config.max_terms = 3;
    fails<std::length_error>([&] { ctx.expand(cubic); });
    fails<std::length_error>([&] { ctx.collect(cubic, x); });
    ctx.config.max_terms = 100;
    ctx.config.max_products = 4;
    fails<std::length_error>([&] { ctx.expand(cubic); });
    fails<std::length_error>([&] { ctx.collect(cubic, x); });
    fails<std::length_error>([&] { ctx.divmod(S::power(x,1000000), x-1, x); });
}
