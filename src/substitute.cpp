#include "symmath.hpp"

#include <unordered_map>

namespace scl2::sym {
namespace {
using S = symobject;
using bindings = S::bindings;
using list = std::vector<S>;

void validate(const bindings& values) {
    for (size_t i = 0; i < values.size(); ++i) {
        const auto& [key, value] = values[i];
        if (key.symtype() != type::variable || value.symtype() == type::none)
            throw std::invalid_argument("substitution requires a variable and a value");
        for (size_t j = 0; j < i; ++j)
            if (key.structurally_equal(values[j].first))
                throw std::invalid_argument("duplicate substitution variable");
    }
}
} // namespace

// A pass is scoped to one immutable input and one environment. Nested
// bindings use separate caches even when they visit the same DAG node.
class rewriter {
    friend class symobject;
    const bindings& values;
    const context* ctx;
    int limit;
    std::vector<std::string_view> active;
    struct entry { int depth; S result; };
    std::unordered_map<const void*, entry> cache;

    template<class N>
    static const N& get(const S& e) { return *std::get<std::shared_ptr<const N>>(e.m_value); }

    static bool same(const S& a, const S& b) {
        return a.same_node(b) || (!a.node_address() && a.structurally_equal(b));
    }

    // A conservative occurrence test also detects symbols in nested limits.
    static bool contains(const S& e, const S& x, int budget) {
        if (budget < 0) throw std::runtime_error("substitution: max depth exceeded");
        auto has = [&](const S& child) { return contains(child, x, budget - 1); };
        switch (e.symtype()) {
        case type::variable: return e.structurally_equal(x);
        case type::add: return std::ranges::any_of(get<sum_node>(e).terms, has);
        case type::multiply: return std::ranges::any_of(get<product_node>(e).factors, has);
        case type::divide: return has(get<divide_node>(e).numerator) || has(get<divide_node>(e).denominator);
        case type::power: return has(get<power_node>(e).base) || has(get<power_node>(e).exponent);
        case type::complex: return has(get<complex_node>(e).real) || has(get<complex_node>(e).imaginary);
        case type::function: {
            const auto& f = get<function_node>(e);
            return (f.subscript && has(*f.subscript)) || (f.superscript && has(*f.superscript))
                || std::ranges::any_of(f.args, has);
        }
        case type::integral: {
            const auto& f = get<integral_node>(e);
            return has(f.variable) || has(f.body) || (f.lower && (has(*f.lower) || has(*f.upper)));
        }
        case type::derivative: {
            const auto& d = get<derivative_node>(e);
            auto v = std::get_if<S>(&d.respect_to);
            return has(d.operand) || (v && has(*v));
        }
        default: return false;
        }
    }

    S binder(const S& e, const function_node& f, int depth) {
        if (ctx || values.empty()) return e;
        // Only sum/prod with i=a and lim with x -> a identify their binder.
        if (!f.subscript || f.subscript->symtype() != type::function)
            throw std::invalid_argument("substitution: unspecified bound variable");
        const auto& lower = get<function_node>(*f.subscript);
        if (f.name == "int" || lower.name != (f.name == "lim" ? "to" : "eq")
            || lower.args[0].symtype() != type::variable)
            throw std::invalid_argument("substitution: unsupported bound variable");
        const S& index = lower.args[0];
        const S& body = f.args.front();
        auto [new_body, bound] = scoped(e, index, body, depth);
        auto rhs = visit(lower.args[1], depth + 2);
        auto upper = f.superscript;
        if (upper) upper = visit(*upper, depth + 1);
        return S::function(f.name, {new_body}, S::function(lower.name, {bound, rhs}), upper);
    }

    std::pair<S,S> scoped(const S& e, const S& index, const S& body, int depth) {
        bindings local;
        bool capture = false;
        for (const auto& [key, value] : values) {
            if (key.structurally_equal(index) || !contains(body, key, limit - depth)) continue;
            local.emplace_back(key, value);
            capture |= contains(value, index, limit - depth);
        }
        auto bound = index;
        if (capture) {
            const auto& v = get<var_node>(index);
            for (int64_t n = 0;; ++n) {
                bound = S::variable(v.name, n);
                if (contains(e, bound, limit - depth)) continue;
                if (!std::ranges::any_of(values, [&](const auto& p) {
                        return contains(p.second, bound, limit - depth) || p.first.structurally_equal(bound);
                    })) break;
            }
            local.emplace_back(index, bound);
        }
        auto new_body = local.empty() ? body : rewriter(local, limit).visit(body, depth + 1);
        return {new_body, bound};
    }

    S integral(const S& e, int depth) {
        const auto& f = get<integral_node>(e);
        if (ctx || values.empty()) return e;
        if (!f.lower) {
            for (const auto& [key, value] : values)
                if (key.structurally_equal(f.variable) ||
                    (contains(f.body, key, limit - depth) && contains(value, f.variable, limit - depth)))
                    throw std::invalid_argument("cannot replace or capture a formal primitive's variable");
            return S::integral(visit(f.body, depth + 1), f.variable);
        }
        auto [body, bound] = scoped(e, f.variable, f.body, depth);
        return S::integral(body, bound, visit(*f.lower, depth + 1), visit(*f.upper, depth + 1));
    }

    S function(const S& e, int depth) {
        const auto& f = get<function_node>(e);
        if (auto sig = find_function_signature(f.name); sig && sig->binds_variable)
            return binder(e, f, depth);
        bool changed = false;
        auto rewrite = [&](const S& input) {
            auto result = visit(input, depth + 1);
            changed |= !same(input, result);
            return result;
        };
        list args;
        args.reserve(f.args.size());
        for (const auto& arg : f.args) args.push_back(rewrite(arg));
        if (ctx) {
            const auto* def = ctx->lookup(f.name, args.size());
            if (def && def->body) {
                if (f.subscript || f.superscript)
                    throw std::invalid_argument("cannot expand a scripted function");
                if (std::ranges::find(active, f.name) != active.end())
                    throw std::logic_error("recursive function definition: " + f.name);
                bindings params;
                for (size_t i = 0; i < args.size(); ++i) params.emplace_back(def->parameters[i], args[i]);
                auto body = rewriter(params, limit).visit(*def->body, depth + 1);
                rewriter nested(values, limit, ctx);
                nested.active = active;
                nested.active.push_back(f.name);
                return nested.visit(body, depth + 1);
            }
        }
        auto sub = f.subscript, sup = f.superscript;
        if (sub) sub = rewrite(*sub);
        if (sup) sup = rewrite(*sup);
        if (!changed) return e;
        return S::function(f.name, std::move(args), std::move(sub), std::move(sup));
    }

    S rewrite(const S& e, int depth) {
        auto child = [&](const S& arg) { return visit(arg, depth + 1); };
        switch (e.symtype()) {
        case type::variable:
            for (const auto& [key, value] : values)
                if (e.structurally_equal(key)) return value;
            return e;
        case type::function: return function(e, depth);
        case type::integral: return integral(e, depth);
        case type::add: case type::multiply: case type::vector: {
            const auto& src = e.symtype() == type::add ? get<sum_node>(e).terms :
                e.symtype() == type::multiply ? get<product_node>(e).factors : get<list>(e);
            list items;
            items.reserve(src.size());
            bool changed = false;
            for (const auto& arg : src) {
                items.push_back(child(arg));
                changed |= !same(items.back(), arg);
            }
            if (!changed) return e;
            if (e.symtype() == type::add) return S::make_addition(std::move(items));
            S result;
            if (e.symtype() == type::vector) result.m_value = std::make_shared<const list>(std::move(items));
            else result.m_value = std::make_shared<const product_node>(product_node{std::move(items)});
            return result;
        }
        case type::divide: {
            const auto& q = get<divide_node>(e);
            auto a = child(q.numerator), b = child(q.denominator);
            return same(a, q.numerator) && same(b, q.denominator) ? e : a / b;
        }
        case type::power: {
            const auto& p = get<power_node>(e);
            auto a = child(p.base), b = child(p.exponent);
            return same(a, p.base) && same(b, p.exponent) ? e : S::power(a, b);
        }
        case type::complex: {
            const auto& z = get<complex_node>(e);
            auto a = child(z.real), b = child(z.imaginary);
            return same(a, z.real) && same(b, z.imaginary) ? e : S::complex(a, b);
        }
        case type::derivative: {
            const auto& d = get<derivative_node>(e);
            if (const auto* path = std::get_if<std::vector<size_t>>(&d.respect_to)) {
                if (ctx) return e;
                auto call = child(d.operand);
                return same(call, d.operand) ? e : S::partial(call, *path);
            }
            if (!values.empty()) throw std::invalid_argument("cannot substitute into a formal derivative");
            return e;
        }
        default: return e;
        }
    }

public:
    rewriter(const bindings& env, int max_depth, const context* c = nullptr)
        : values(env), ctx(c), limit(max_depth) {}

    S visit(const S& e, int depth = 0) {
        if (depth > limit) throw std::runtime_error("substitution: max depth exceeded");
        if (!e.shared_node() || e.symtype() == type::variable) return rewrite(e, depth);
        const auto* key = e.node_address();
        auto it = cache.find(key);
        if (it != cache.end() && it->second.depth == depth) return it->second.result;
        auto result = rewrite(e, depth);
        cache.insert_or_assign(key, entry{depth, result});
        return result;
    }
};

bool S::contains_variable(const S& variable, int budget) const {
    return rewriter::contains(*this, variable, budget);
}

S S::substitute(const S& variable, const S& value) const { return substitute({{variable, value}}); }

S S::substitute(const bindings& values) const {
    validate(values);
    return rewriter(values, run_config{}.max_depth).visit(*this);
}

void context::define_function(std::string name, list params, S body) {
    if (name.empty() || find_function_signature(name) || body.symtype() == type::none)
        throw std::invalid_argument("invalid function definition or reserved name");
    bindings keys;
    for (const auto& p : params) keys.emplace_back(p, p);
    validate(keys);
    definition def{params.size(), {}, std::move(params), std::move(body)};
    if (!definitions_.try_emplace(std::move(name), std::move(def)).second)
        throw std::invalid_argument("duplicate function definition");
    has_bodies_ = true;
}

S context::expand_calls(const S& e) const {
    const bindings empty;
    return rewriter(empty, config.max_depth, this).visit(e);
}

S context::evaluate(const S& e, const bindings& values) const {
    validate(values);
    auto expanded = has_bodies_ ? expand_calls(e) : e;
    return simplify(rewriter(values, config.max_depth).visit(expanded));
}
} // namespace scl2::sym
