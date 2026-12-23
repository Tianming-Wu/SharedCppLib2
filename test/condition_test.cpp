#include <condition.hpp>

#include <cassert>

int main()
{
    using namespace scl2;
    auto expr = condition_expression::parse("A & (B | C)");
    assert(expr.valid());

    auto dumped = condition_expression::dump(expr);
    auto loaded = condition_expression::load(dumped);
    assert(loaded.valid());
    assert(condition_node::to_string(loaded) == condition_node::to_string(expr));

    bool a = true;
    bool b = false;
    bool c = true;
    loaded.setFunction("A", [&] { return a; });
    loaded.setFunction("B", [&] { return b; });
    loaded.setFunction("C", [&] { return c; });
    assert(loaded.evaluate());
    c = false;
    assert(!loaded.evaluate());
    b = true;
    assert(loaded.evaluate());
    a = false;
    assert(!loaded.evaluate());

    auto simplified = condition_simplifier::simplify(condition_expression::parse("A & {true}"));
    simplified.setFunction("A", [&] { return a; });
    assert(!simplified.evaluate());
    a = true;
    assert(simplified.evaluate());
}
