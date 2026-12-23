#include "symmath.hpp"

namespace scl2::sym {
namespace {
using S = symobject;
S fn(const char* name, const S& x) { return S::function(name, {x}); }
S square(const S& x) { return S::power(x, 2); }

// Each entry describes the outer derivative only. The differentiator owns
// traversal, the chain rule, and the rules for log with an explicit base.
constexpr function_signature functions[] = {
    {"sin", 1, 1, [](const S& x) { return fn("cos", x); }},
    {"cos", 1, 1, [](const S& x) { return -fn("sin", x); }},
    {"tan", 1, 1, [](const S& x) { return S(1) / square(fn("cos", x)); }},
    {"cot", 1, 1, [](const S& x) { return S(-1) / square(fn("sin", x)); }},
    {"sec", 1, 1, [](const S& x) { return fn("sec", x) * fn("tan", x); }},
    {"csc", 1, 1, [](const S& x) { return -fn("csc", x) * fn("cot", x); }},
    {"sinh", 1, 1, [](const S& x) { return fn("cosh", x); }},
    {"cosh", 1, 1, [](const S& x) { return fn("sinh", x); }},
    {"tanh", 1, 1, [](const S& x) { return S(1) / square(fn("cosh", x)); }},
    {"coth", 1, 1, [](const S& x) { return S(-1) / square(fn("sinh", x)); }},
    {"arcsin", 1, 1, [](const S& x) { return S(1) / fn("sqrt", S(1) - square(x)); }},
    {"arccos", 1, 1, [](const S& x) { return S(-1) / fn("sqrt", S(1) - square(x)); }},
    {"arctan", 1, 1, [](const S& x) { return S(1) / (S(1) + square(x)); }},
    {"arccot", 1, 1, [](const S& x) { return S(-1) / (S(1) + square(x)); }},
    {"exp", 1, 1, [](const S& x) { return fn("exp", x); }},
    {"sqrt", 1, 1, [](const S& x) { return S(1) / (S(2) * fn("sqrt", x)); }},
    {"ln", 1, 1, [](const S& x) { return S(1) / x; }},
    {"log", 1, 2, [](const S& x) { return S(1) / x; }}, // unary log is natural
    {"abs", 1, 1}, {"min", 1, -1}, {"max", 1, -1},
    {"sum", 1, 1, nullptr, true}, {"prod", 1, 1, nullptr, true},
    {"int", 1, 1, nullptr, true}, {"lim", 1, 1, nullptr, true},
    {"eq", 2, 2}, {"to", 2, 2}
};
} // namespace

const function_signature* find_function_signature(std::string_view name) {
    for (const auto& sig : functions)
        if (sig.name == name) return &sig;
    return nullptr;
}

void context::register_function(std::string name, size_t arity, partial_rule rule) {
    if (name.empty() || !rule || find_function_signature(name))
        throw std::invalid_argument("symmath: invalid function definition or reserved name");
    if (!definitions_.try_emplace(std::move(name), definition{arity, std::move(rule)}).second)
        throw std::invalid_argument("symmath: duplicate function definition");
}

const context::definition* context::lookup(std::string_view name, size_t arity) const {
    const auto it = definitions_.find(name);
    if (it == definitions_.end()) return nullptr;
    if (it->second.arity != arity)
        throw std::invalid_argument("symmath: wrong argument count for " + std::string(name));
    return &it->second;
}

symobject context::function(std::string name, std::vector<symobject> args) const {
    lookup(name, args.size());
    return symobject::function(std::move(name), std::move(args));
}

} // namespace scl2::sym
