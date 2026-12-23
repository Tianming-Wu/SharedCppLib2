#include "latex.hpp"
#include "tensor.hpp"

#include <cassert>
#include <iostream>

using scl2::parse_latex;
using scl2::latex_printer;
using scl2::sym::symobject;

static void check(std::string_view input, std::string_view expected) {
    const auto source = parse_latex(input);
    const auto original = source.copy();
    const auto simplified = source.run();
    const auto output = latex_printer::render(simplified);
    if (output != expected)
        std::cerr << input << " -> " << output << " (expected " << expected << ")\n";
    assert(output == expected);
    assert(source.structurally_equal(original));
    assert(simplified.structurally_equal(simplified.run()));
    assert(simplified.structurally_equal(parse_latex(output).run()));
}

template<class Exception, class F>
void fails(F f) {
    try { f(); assert(false); } catch (const Exception&) {}
}

int main() {
    check("2x+3x", "5x");
    check("2(x+y)-(x+y)+x", "2x + y");
    check("x-x", "0");
    check("xy+yx", "2xy");
    check("2x-3x", "-x");
    check("x*x*x^2", "{x}^{4}");
    check("x_1+x_2", "x_{1} + x_{2}");
    check("6/8", R"(\frac{3}{4})");
    check("1/6+1/3", R"(\frac{1}{2})");
    check("x/2+x/3", R"(\frac{5}{6}x)");
    check("(-6)/(-3)", "2");
    check("0.10+0.2", R"(\frac{3}{10})");
    check("9007199254740993*0.5", R"(\frac{9007199254740993}{2})");
    check("(2+3)^2", "25");
    check("(2/3)^{-3}", R"(\frac{27}{8})");
    check("-2^2", "-4");
    check(R"(\sqrt{8}+\sqrt{2})", R"(3\sqrt{2})");
    check(R"(\sqrt{2}\sqrt{2})", "2");
    check(R"(\sqrt{4/9})", R"(\frac{2}{3})");
    check(R"(\sqrt{9223372030926249001})", "3037000499");
    check(R"(2\sin(x)+\sin(x))", R"(3\sin(x))");
    check(R"(\cos(0)+\sin(0))", "1");
    check(R"(\sin(x+0)+\sin(x))", R"(2\sin(x))");
    check("x/x", R"(\frac{x}{x})");
    check("0^0", "{0}^{0}");
    assert(parse_latex("1/x-1/x").run().symtype() == sym::type::add);
    assert(parse_latex("0*(1/x)").run().symtype() == sym::type::multiply);

    const auto root = parse_latex(R"(\sqrt{x^2})");
    scl2::sym::context real, positive;
    real.assume_real("x");
    positive.assume_positive("x");
    assert(latex_printer::render(real.simplify(root)) == R"(\left|x\right|)");
    assert(positive.simplify(root).structurally_equal(symobject::variable("x")));
    assert(root.run().structurally_equal(root));
    assert(positive.simplify(parse_latex("x/x")).structurally_equal(1));
    assert(!positive.simplify(parse_latex("x_1/x_1")).structurally_equal(1));
    const auto bound = parse_latex(R"(\sum_{x=1}^{3}\sqrt{x^2})");
    assert(positive.simplify(bound).structurally_equal(bound));
    assert(!bound.structurally_equal(parse_latex(R"(\sum_{x=1}^{4}\sqrt{x^2})")));

    const auto mixed = symobject(9007199254740993LL) * symobject(0.5);
    assert(mixed.run().symtype() == sym::type::multiply);
    assert(latex_printer::render(mixed) == R"(9007199254740993\cdot 0.5)");
    sym::run_config cfg;
    cfg.int_float = sym::run_config::int_float_mode::merge_as_float;
    assert(mixed.run(cfg).symtype() == sym::type::floatpoint);
    assert((symobject::complex(2, 3) + symobject::complex(1, -3)).run().structurally_equal(3));

    const symobject min(INT64_MIN);
    assert((min / min).run().structurally_equal(1));
    assert((min / 2).run().structurally_equal(INT64_MIN / 2));
    fails<std::domain_error>([] { parse_latex("x/(1-1)").run(); });
    fails<std::domain_error>([] { parse_latex("0^{-1}").run(); });
    fails<std::overflow_error>([&] { (min / -1).run(); });
    fails<std::overflow_error>([] { (symobject(INT64_MAX) + 1).run(); });
    fails<std::overflow_error>([] { parse_latex("2^{63}").run(); });
    fails<std::overflow_error>([] { symobject{UINT64_MAX}; });
    cfg.max_depth = 1;
    fails<std::runtime_error>([&] { root.run(cfg); });

    scl2::matrix<symobject> a(1, 2, [](size_t, size_t j) {
        return j ? symobject(2) : symobject::variable("x");
    });
    auto b = a * scl2::matrix<symobject>::identity(2) + a;
    assert(latex_printer::render(b(0, 0).run()) == "2x");
    assert(b(0, 1).run().structurally_equal(4));

    using Q = scl2::num::rational64;
    const symobject half(Q(2, 4));
    assert(half.exact_value() == Q(1, 2));
    assert(symobject(Q(6, 3)).symtype() == sym::type::integer);
    assert(!symobject(0.5).exact_value());
    assert((half + half).run().exact_value() == 1);
    assert(!half.same_node(half));

    assert((symobject(INT64_MAX) * Q(1, INT64_MAX)).run().exact_value() == 1);
    assert((symobject(4) * 3 * 5).run().exact_value() == 60);
    fails<std::overflow_error>([] { (symobject(INT64_MAX) * 2).run(); });
    const auto x = symobject::variable("x");
    const auto original = x + 1;
    auto alias = original;
    assert(alias.same_node(original) && original.copy().same_node(original));
    assert(!original.same_node(x + 1) && original.structurally_equal(x + 1));
    auto nested = symobject::function("sin", {alias});
    alias.append_component(2);
    assert(!alias.same_node(original));
    assert(original.structurally_equal(x + 1));
    assert(alias.run().structurally_equal((x + 3).run()));
    assert(nested.structurally_equal(symobject::function("sin", {x + 1})));
    const auto normal = nested.run();
    assert(normal.same_node(normal.run()));

    auto product = symobject(2) * x;
    auto copy = product;
    copy.append_component(x);
    assert(product.run().same_node(product));
    assert(copy.run().structurally_equal(parse_latex("2x^2").run()));
    auto moved = std::move(copy);
    assert(copy.symtype() == sym::type::none && moved.symtype() == sym::type::multiply);

    const auto shared = symobject::function("sin", {x});
    const auto deeper = symobject::function("cos", {shared});
    const auto paths = symobject::function("f", {shared, deeper});
    sym::run_config limit;
    limit.max_depth = 2;
    fails<std::runtime_error>([&] { paths.run(limit); });
    limit.max_depth = 3;
    assert(paths.run(limit).structurally_equal(paths));
    auto transposed = a.transpose();
    assert(transposed(0, 0).same_node(a(0, 0)));
    auto identity = scl2::matrix<Q>::identity(2);
    assert((identity * Q(1, 2))(0, 0) == Q(1, 2));
}
