#include "latex.hpp"

#include <cassert>

using S = scl2::sym::symobject;
using Q = scl2::num::rational64;
using scl2::parse_latex;
using scl2::latex_printer;
using namespace scl2::sym::constants;

template<class E, class F>
static void fails(F f) {
    try { f(); assert(false); } catch (const E&) {}
}

int main() {
    const auto x = S::variable("x"), y = S::variable("y"), i = S::variable("i");
    const auto original = x - y;
    assert(original.substitute({{x, y}, {y, x}}).structurally_equal(y - x));
    assert(original.substitute({{x, y}, {y, 1}}).run().structurally_equal((y - 1).run()));
    assert(original.substitute(i, 2).same_node(original));
    assert(S::variable("x", 1).substitute(x, 0).symtype() == sym::type::variable);
    assert(S::complex(x,y).substitute({{x,2},{y,0}}).run().exact_value() == 2);
    assert((x / 3).substitute(x, 2).run().exact_value() == Q(2,3));
    assert(S::function("g", {x}).diff(x).substitute(x, 2)
        .structurally_equal(S::partial(S::function("g", {2}), {0})));
    fails<std::invalid_argument>([&] { x.substitute({{x,1},{x,2}}); });
    fails<std::invalid_argument>([&] { x.substitute(pi, 3); });
    fails<std::domain_error>([&] { (S(1)/x).substitute(x, 0).run(); });

    assert(!e.structurally_equal(S::variable("e")));
    assert(!pi.structurally_equal(S::variable("pi")));
    assert(pi.diff(x).exact_value() == 0);
    assert(S::power(e, x).diff(x).structurally_equal(S::power(e, x)));
    assert(parse_latex(R"(\exp(1))").run().structurally_equal(e));
    assert(parse_latex(R"(\ln(\mathrm{e}))").run().exact_value() == 1);
    assert(parse_latex(latex_printer::render(pi * x)).structurally_equal(pi * x));
    assert(parse_latex(R"(\sin(\pi/6))").run().exact_value() == Q(1,2));
    assert(parse_latex(R"(\cos(-\pi/3))").run().exact_value() == Q(1,2));
    assert(parse_latex(R"(\sin(3\pi/2))").run().exact_value() == -1);
    assert(parse_latex(R"(\sin(\pi/7))").run().symtype() == sym::type::function);
    assert(parse_latex(R"(\cos(9223372036854775807\pi))").run().exact_value() == -1);
    for (int k = -48; k <= 48; ++k) {
        if (k % 2 && k % 3) continue;
        auto a = S(Q(k,12)) * pi;
        auto s = S::function("sin", {a}).run(), c = S::function("cos", {a}).run();
        assert((s*s + c*c).run().exact_value() == 1);
    }

    sym::context ctx;
    ctx.define_function("f", {x}, parse_latex(R"(x^2+\sin(x))"));
    const auto f = ctx.function("f", {x});
    const auto df = ctx.differentiate(f, x);
    assert(df.structurally_equal(parse_latex(R"(2x+\cos(x))").run()));
    auto result = ctx.evaluate(df, {{x, pi / 6}});
    assert(result.structurally_equal(parse_latex(R"(\pi/3+\sqrt{3}/2)").run()));
    assert(result.structurally_equal(parse_latex(latex_printer::render(result)).run()));
    assert(f.run().structurally_equal(f));
    ctx.define_function("g", {x, y}, x - y);
    assert(ctx.simplify(ctx.function("g", {y,x})).structurally_equal((y-x).run()));
    ctx.define_function("h", {y}, ctx.function("f", {y}) + x);
    assert(ctx.evaluate(ctx.function("h", {0}), {{x, 7}}).exact_value() == 7);
    assert(ctx.differentiate(ctx.function("h", {y}), x).exact_value() == 1);
    fails<std::invalid_argument>([&] { ctx.define_function("f", {x}, 3); });
    fails<std::invalid_argument>([&] { ctx.define_function("dup", {x,x}, 3); });
    fails<std::invalid_argument>([&] { ctx.define_function("sin", {x}, 3); });
    fails<std::invalid_argument>([&] { ctx.simplify(S::function("f", {x,y})); });
    ctx.define_function("a", {x}, S::function("b",{x}));
    ctx.define_function("b", {y}, S::function("a",{y}));
    fails<std::logic_error>([&] { ctx.simplify(ctx.function("a", {1})); });

    const auto bound = parse_latex(R"(\sum_{i=1}^{n}(i+x))");
    assert(bound.substitute(i, 2).structurally_equal(bound));
    assert(bound.substitute(x,i).structurally_equal(parse_latex(R"(\sum_{i_0=1}^{n}(i_0+i))")));
    assert(bound.substitute(S::variable("n"), 4).structurally_equal(parse_latex(R"(\sum_{i=1}^4(i+x))")));
    assert(parse_latex(R"(\lim_{x \to y} x)").substitute({{x,1},{y,0}})
        .structurally_equal(parse_latex(R"(\lim_{x \to 0} x)")));
    fails<std::invalid_argument>([&] { parse_latex(R"(\int_0^1 x)").substitute(x,y); });
}
