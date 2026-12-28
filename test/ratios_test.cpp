#include "latex.hpp"

#include <cassert>
#include <random>

using scl2::parse_latex;
using S = scl2::sym::symobject;
using Q = scl2::num::rational64;
using scl2::sym::solution_kind;
using scl2::sym::context;

template<class E, class F>
static void fails(F f) {
    try { f(); assert(false); } catch (const E&) {}
}

int main() {
    context ctx;
    const auto x = S::variable("x");
    for (auto input : {"0", "x^2+1", "1/(x^2-1)", "(2x+1)/(x-2)^3",
                       "(x^4+2)/(2x(x+1)^2)", "1/((x-1)(x^2+1))", "1/x^3+2/x"}) {
        auto e = parse_latex(input);
        auto a = ctx.apart(e, x);
        assert(ctx.cancel(a.expression() - e, x).numerator.exact_value() == 0);
        for (Q t : {Q(-3), Q(1,2), Q(3)}) assert(a.at(t) == ctx.together(e, x).at(t));
    }
    auto pole = ctx.apart(parse_latex("(2x+1)/(x-2)^3"), x);
    assert(pole.poles.size() == 2 && pole.poles[0].root == 2);
    assert(pole.poles[0].order == 3 && pole.poles[0].coefficient == 5);
    assert(pole.poles[1].order == 2 && pole.poles[1].coefficient == 2);
    auto hole = ctx.apart(parse_latex("(x^2-1)/(x-1)"), x);
    assert(hole.poles.empty() && hole.at(2) == 3);
    fails<std::domain_error>([&] { hole.at(1); });
    fails<std::length_error>([&] { ctx.apart(parse_latex("1/x^{1000000}"), x); });
    auto together = ctx.together(parse_latex("1/x+1/(x+1)"), x);
    assert(together.numerator.run().structurally_equal(parse_latex("2x+1").run()));
    assert(together.denominator.run().structurally_equal(parse_latex("x^2+x").run()));
    assert(together.nonzero.size() == 2 && together.at(2) == Q(5,6));
    fails<std::domain_error>([&] { together.at(0); });
    fails<std::domain_error>([&] { together.at(-1); });
    auto lcd = ctx.together(parse_latex("1/x+1/x^2"), x);
    assert(lcd.denominator.structurally_equal(S::power(x, 2)));
    assert(lcd.at(3) == Q(4,9));
    assert(ctx.together(parse_latex("1/2+1/3"), x).at(0) == Q(5,6));
    assert(ctx.together(parse_latex("1/(2x)+1/(3x)"), x).at(2) == Q(5,12));

    auto source = parse_latex("(x^2-1)/(x-1)");
    auto reduced = ctx.cancel(source, x);
    assert(reduced.expression().structurally_equal(x + 1));
    assert(reduced.nonzero.size() == 1 && reduced.at(-1) == 0);
    fails<std::domain_error>([&] { reduced.at(1); });
    assert(ctx.together(source, x).denominator.run().structurally_equal((x-1).run()));
    assert(source.structurally_equal(parse_latex("(x^2-1)/(x-1)")));
    for (auto text : {"1/(1/x)", "x/x", "0/x", "x^0", "x^{-2}", "1/x-1/x", "0*(1/x)"}) {
        auto form = ctx.cancel(parse_latex(text), x);
        fails<std::domain_error>([&] { form.at(0); });
        assert(form.at(2) == parse_latex(text).substitute(x, 2).run().exact_value());
    }
    auto nested = ctx.cancel(parse_latex("(1/x)/(1/(x-1))"), x);
    assert(nested.at(3) == Q(2,3));
    fails<std::domain_error>([&] { nested.at(0); });
    fails<std::domain_error>([&] { nested.at(1); });
    fails<std::domain_error>([&] { ctx.cancel(parse_latex("1/(x-x)"), x); });
    fails<std::domain_error>([&] { ctx.cancel(parse_latex("x^{1/2}"), x); });
    fails<std::domain_error>([&] { ctx.together(parse_latex("1/y"), x); });
    fails<std::invalid_argument>([&] { ctx.solve_real(x, 1); });

    auto solve = [&](std::string_view text) { return ctx.solve_real(parse_latex(text), x); };
    for (auto text : {"1=0", "x^2+1=0", "(x^2-1)/(x-1)=2", "1/(1/x)=0",
                      "(x^2-2)^2/(x^2-2)=0", "x^0=2"}) {
        auto r = solve(text);
        assert(r.kind == solution_kind::finite && r.roots.empty());
    }
    auto identity = solve("x/x=1");
    assert(identity.kind == solution_kind::all_in_domain && identity.nonzero.size() == 1);
    assert(solve("x=x").kind == solution_kind::all_in_domain);
    assert(solve("2x+1=4").roots.at(0).exact_value() == Q(3,2));
    assert(solve("1/x=2").roots.at(0).exact_value() == Q(1,2));
    assert(solve("(x-1)^4=0").roots.size() == 1);
    assert(solve("x^{1000000}=0").roots.at(0).exact_value() == 0);
    auto repeated = parse_latex("(x^2-2)^3");
    assert(ctx.factor(repeated.expand(), x).symtype() == sym::type::power);
    assert(ctx.factor(repeated.expand(), x).expand().structurally_equal(repeated.expand()));
    assert(ctx.solve_real(repeated, x).roots.size() == 2);
    assert(solve("(x^2+1)^2").kind == solution_kind::finite && solve("(x^2+1)^2").roots.empty());
    auto irr = solve("x^2=2");
    assert(irr.roots.size() == 2);
    for (const auto& root : irr.roots)
        assert((root * root).run().exact_value() == 2);
    auto partial = solve("(x-1)^2(x^3-x+1)=0");
    assert(partial.kind == solution_kind::unresolved && partial.roots.size() == 1);
    assert(partial.roots.front().exact_value() == 1);
    assert(partial.residual.run().structurally_equal(parse_latex("x^3-x+1").run()));
    ctx.define_function("f", {x}, source);
    auto call = ctx.function("f", {x});
    assert(ctx.solve_real(call - 2, x).roots.empty());
    assert(ctx.cancel(call, x).at(0) == 1);
    context positive;
    positive.assume_positive("x");
    for (auto text : {"x^2=2", "x^2=4", "x(x-1)=0"}) {
        auto r = positive.solve_real(parse_latex(text), x);
        assert(r.positive_only && r.roots.size() == 1);
    }
    assert(positive.solve_real(parse_latex("x^2+4x+1"), x).roots.empty());
    assert(positive.solve_real(parse_latex("x^2-4x+1"), x).roots.size() == 2);
    assert(positive.cancel(x / x, x).nonzero.size() == 1);

    for (auto text : {"0", "3/2", "2x^2-3x-2", "x^3-6x^2+11x-6", "(x-2)^3",
                      "x^3+x+1", "x^4-1", "x^2(x+3)", "x^3/2+2x^2+x/2+2"}) {
        auto e = parse_latex(text);
        assert(ctx.factor(e, x).expand().structurally_equal(e.expand()));
    }
    assert(ctx.factor(parse_latex("x^2-1"), x).symtype() == sym::type::multiply);
    std::mt19937 rng(873);
    std::uniform_int_distribution<int> v(-4,4);
    for (int trial = 0; trial < 100; ++trial) {
        int a = v(rng), b = v(rng), c = v(rng);
        auto poly = (x-a)*(x-b)*(x-c);
        auto roots = ctx.solve_real(poly.expand(), x);
        assert(roots.kind == solution_kind::finite);
        std::set<int> expected{a,b,c};
        for (auto& r : roots.roots) {
            assert(r.exact_value()->is_integer());
            assert(expected.erase(static_cast<int>(r.exact_value()->numerator())) == 1);
        }
        assert(expected.empty());
        auto fraction = ctx.cancel(poly / ((x-b)*(x-c)), x);
        assert(fraction.expression().run().structurally_equal((x-a).run()));
        fails<std::domain_error>([&] { fraction.at(b); });
        assert(fraction.at(5) == 5-a);
    }
    ctx.config.max_products = 4;
    fails<std::length_error>([&] { ctx.factor(parse_latex("x^3+99991"), x); });
    fails<std::length_error>([&] { solve("1/(1+x)=x^2"); });
}
