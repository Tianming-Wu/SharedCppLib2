#include "symmath.hpp"

#include <unordered_map>

namespace scl2::sym {
namespace {
using S = symobject;
using list = std::vector<S>;
using indices = std::vector<size_t>;

bool zero(const S& x) { return x.exact_value() == 0; }
S ln(const S& x) { return S::function("ln", {x}); }

S times(const S& a, const S& b) {
    if (a.exact_value() == 1) return b;
    if (b.exact_value() == 1) return a;
    return a * b;
}
} // namespace

symobject symobject::partial(symobject call, indices positions) {
    if (call.symtype() != type::function || positions.empty())
        throw std::invalid_argument("partial: expected a function and argument positions");
    const auto& f = *std::get<std::shared_ptr<const function_node>>(call.m_value);
    if (f.subscript || f.superscript)
        throw std::invalid_argument("partial: scripted functions require a formal derivative");
    for (auto i : positions)
        if (i >= f.args.size()) throw std::out_of_range("partial: invalid argument position");
    S result;
    result.m_value = std::make_shared<const derivative_node>(
        derivative_node{std::move(call), std::move(positions)});
    return result;
}

class differentiator {
    const context& ctx;
    const S& variable;
    struct entry { int depth; S result; };
    std::unordered_map<const void*, entry> cache;

    template<class Node>
    static const Node& get(const S& e) {
        return *std::get<std::shared_ptr<const Node>>(e.m_value);
    }

    S formal(const S& e) const {
        S result;
        result.m_value = std::make_shared<const derivative_node>(derivative_node{e, variable});
        return result;
    }

    static S sum(list terms) {
        if (terms.empty()) return 0;
        if (terms.size() == 1) return std::move(terms.front());
        return S::make_addition(std::move(terms));
    }

    S product(const list& fs, int depth) {
        list terms;
        for (size_t i = 0; i < fs.size(); ++i) {
            auto d = visit(fs[i], depth + 1);
            if (zero(d)) continue;
            // Copy the flat list of handles once per nonzero summand.
            auto factors = fs;
            factors[i] = std::move(d);
            S term;
            term.m_value = std::make_shared<const product_node>(product_node{std::move(factors)});
            terms.push_back(std::move(term));
        }
        return sum(std::move(terms));
    }

    static S quotient(const S& a, const S& b, const S& da, const S& db) {
        if (zero(db)) return zero(da) ? S(0) : da / b;
        auto numerator = zero(da) ? -times(a, db) : times(da, b) - times(a, db);
        return numerator / S::power(b, 2);
    }

    S power(const S& e, int depth) {
        const auto& p = get<power_node>(e);
        const auto& u = p.base;
        const auto& v = p.exponent;
        auto du = visit(u, depth + 1);
        auto dv = visit(v, depth + 1);
        if (zero(dv)) {
            if (zero(du) || zero(v)) return 0;
            if (v.exact_value() == 1) return du;
            return times(v * S::power(u, v - 1), du);
        }
        // Logarithmic differentiation where the selected logarithm is differentiable.
        auto exponent_term = times(dv, ln(u));
        if (zero(du)) return e * exponent_term;
        if (u.structurally_equal(v)) return e * (exponent_term + du);
        return e * (exponent_term + times(v, du) / u);
    }

    S chain(const S& call, int depth, const indices& previous = {}) {
        const auto& f = get<function_node>(call);
        const auto* sig = find_function_signature(f.name);
        const auto* user = ctx.lookup(f.name, f.args.size());
        if (previous.empty()) {
            if (f.name == "log" && !f.superscript &&
                ((f.args.size() == 2 && !f.subscript) || (f.args.size() == 1 && f.subscript))) {
                const auto& u = f.args[0];
                const auto& b = f.subscript ? *f.subscript : f.args[1];
                auto du = visit(u, depth + 1);
                auto db = visit(b, depth + 1);
                if (zero(db)) return zero(du) ? S(0) : du / (u * ln(b));
                return quotient(ln(u), ln(b), zero(du) ? S(0) : du / u, db / b);
            }
            if (f.subscript || f.superscript || (sig && sig->binds_variable) ||
                f.name == "eq" || f.name == "to") return formal(call);
            // On real intervals away from zeros, d ln|p| = p'/p.
            if (f.name == "ln" && f.args.size() == 1 && f.args[0].symtype() == type::function) {
                const auto& inner = get<function_node>(f.args[0]);
                const auto& v = get<var_node>(variable);
                if (inner.name == "abs" && inner.args.size() == 1 && !inner.subscript && !inner.superscript
                    && !v.subscript && (ctx.real_.contains(v.name) || ctx.positive_.contains(v.name))) {
                    const auto& p = inner.args.front();
                    try {
                        auto coefficients = ctx.coefficients(p, variable);
                        bool real = true;
                        for (const auto& [k, c] : coefficients) real &= c.exact_value().has_value();
                        if (real) return visit(p, depth + 1) / p;
                    } catch (const std::domain_error&) {
                        // Keep the ordinary chain rule for non-polynomial arguments.
                    }
                }
            }
            if (f.name == "abs") {
                const auto& u = f.args.front();
                if (u.symtype() == type::variable) {
                    const auto& v = get<var_node>(u);
                    if (!v.subscript && ctx.positive_.contains(v.name)) return visit(u, depth + 1);
                }
            }
        }
        list terms;
        for (size_t i = 0; i < f.args.size(); ++i) {
            auto inner = visit(f.args[i], depth + 1);
            if (zero(inner)) continue;
            S outer;
            if (previous.empty() && user && user->partial) {
                outer = user->partial(f.args, i);
                if (outer.symtype() == type::none)
                    throw std::invalid_argument("symmath: empty partial derivative");
            } else if (previous.empty() && sig && sig->derivative && f.args.size() == 1) {
                outer = sig->derivative(f.args.front());
            } else {
                auto path = previous;
                path.push_back(i);
                outer = S::partial(call, std::move(path));
            }
            if (zero(outer)) continue;
            if (outer.symtype() == type::divide) {
                const auto& q = get<divide_node>(outer);
                terms.push_back(times(q.numerator, inner) / q.denominator);
            } else terms.push_back(times(outer, inner));
        }
        return sum(std::move(terms));
    }

    S derive(const S& e, int depth) {
        switch (e.symtype()) {
        case type::constant: case type::integer: case type::fraction: case type::floatpoint: return 0;
        case type::variable: return e.structurally_equal(variable) ? 1 : 0;
        case type::complex: {
            const auto& z = get<complex_node>(e);
            return S::complex(visit(z.real, depth + 1), visit(z.imaginary, depth + 1));
        }
        case type::add: {
            list terms;
            for (const auto& t : get<sum_node>(e).terms) {
                auto d = visit(t, depth + 1);
                if (!zero(d)) terms.push_back(std::move(d));
            }
            return sum(std::move(terms));
        }
        case type::multiply: return product(get<product_node>(e).factors, depth);
        case type::divide: {
            const auto& q = get<divide_node>(e);
            return quotient(q.numerator, q.denominator,
                visit(q.numerator, depth + 1), visit(q.denominator, depth + 1));
        }
        case type::power: return power(e, depth);
        case type::function: return chain(e, depth);
        case type::integral: {
            const auto& f = get<integral_node>(e);
            if (!f.lower && variable.structurally_equal(f.variable)) return f.body;
            return formal(e);
        }
        case type::derivative: {
            const auto& d = get<derivative_node>(e);
            if (auto path = std::get_if<indices>(&d.respect_to))
                return chain(d.operand, depth + 1, *path);
            return formal(e);
        }
        case type::none: throw std::invalid_argument("diff: empty expression");
        default: return formal(e);
        }
    }

public:
    differentiator(const context& c, const S& x) : ctx(c), variable(x) {}

    // Only visit nodes in the immutable input DAG. Generated terms never become cache keys.
    S visit(const S& e, int depth = 0) {
        if (depth > ctx.config.max_depth) throw std::runtime_error("diff: max depth exceeded");
        if (!depth || !e.shared_node() || e.symtype() == type::variable) return derive(e, depth);
        auto key = e.node_address();
        auto it = cache.find(key);
        if (it != cache.end() && it->second.depth == depth) return it->second.result;
        auto result = derive(e, depth);
        cache.insert_or_assign(key, entry{depth, result});
        return result;
    }
};

symobject context::differentiate(const S& e, const S& variable) const {
    if (variable.symtype() != type::variable)
        throw std::invalid_argument("diff: expected a variable");
    const auto input = simplify(e);
    return simplify(differentiator(*this, variable).visit(input));
}

symobject symobject::diff(const S& variable) const {
    static const context defaults;
    return defaults.differentiate(*this, variable);
}
} // namespace scl2::sym
