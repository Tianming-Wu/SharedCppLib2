#include "symmath.hpp"

#include <algorithm>

namespace scl2::sym {
using S = symobject;

S S::integral(S body, S variable, std::optional<S> lower, std::optional<S> upper) {
    if (variable.symtype() != type::variable || body.symtype() == type::none ||
        lower.has_value() != upper.has_value() ||
        (lower && (lower->symtype() == type::none || upper->symtype() == type::none)))
        throw std::invalid_argument("integral: expected body, variable and optional pair of bounds");
    S result;
    result.m_value = std::make_shared<const integral_node>(integral_node{
        std::move(body), std::move(variable), std::move(lower), std::move(upper)});
    return result;
}

class integrator {
    const context& ctx;
    const S& x;

    template<class N> static const N& get(const S& e) {
        return *std::get<std::shared_ptr<const N>>(e.m_value);
    }

    static std::optional<S> elementary(const function_node& f) {
        if (f.args.size() != 1 || f.subscript || f.superscript) return {};
        if (f.name == "sin") return -S::function("cos", f.args);
        if (f.name == "cos") return S::function("sin", f.args);
        if (f.name == "exp") return S::function("exp", f.args);
        if (f.name == "sinh") return S::function("cosh", f.args);
        if (f.name == "cosh") return S::function("sinh", f.args);
        return {};
    }

    // Check the original tree before cancellation or endpoint substitution.
    bool entire(const S& e, int depth) const {
        if (depth > ctx.config.max_depth) throw std::runtime_error("integrate: max depth exceeded");
        auto safe = [&](const S& a) { return entire(a, depth + 1); };
        switch (e.symtype()) {
        case type::integer: case type::fraction: case type::constant: case type::variable: return true;
        case type::add: return std::ranges::all_of(get<sum_node>(e).terms, safe);
        case type::multiply: return std::ranges::all_of(get<product_node>(e).factors, safe);
        case type::power: {
            const auto& p = get<power_node>(e);
            auto n = p.exponent.exact_value();
            return n && n->is_integer() && n->numerator() > 0 && safe(p.base);
        }
        case type::divide: {
            const auto& q = get<divide_node>(e);
            auto d = q.denominator.exact_value();
            return d && d->numerator() && safe(q.numerator);
        }
        case type::function: {
            const auto& f = get<function_node>(e);
            return elementary(f) && safe(f.args.front());
        }
        default: return false;
        }
    }

    std::optional<polynomial_coefficients> poly(const S& e) const {
        try { return ctx.coefficients(e, x); }
        catch (const std::domain_error&) { return {}; }
    }

    // Match multiplier = c * u' by comparing sparse coefficients.
    std::optional<S> chain(const S& call, const S& multiplier) const {
        const auto& f = get<function_node>(call);
        auto base = elementary(f);
        if (!base || !poly(f.args.front())) return {};
        auto d = poly(ctx.differentiate(f.args.front(), x));
        auto p = poly(multiplier);
        if (!d || d->empty() || !p || d->size() != p->size()) return {};
        auto lead = d->begin()->second.exact_value();
        if (!lead || !lead->numerator()) return {};
        S c = ctx.simplify(p->begin()->second / S(*lead));
        for (const auto& [k, a] : *d)
            if (!p->contains(k) || !ctx.simplify(c * a).structurally_equal(p->at(k))) return {};
        return c * *base;
    }

    std::optional<S> primitive(const S& e) const {
        if (!e.contains_variable(x, ctx.config.max_depth)) return e * x;
        if (e.symtype() == type::add) {
            std::vector<S> terms;
            for (const auto& t : get<sum_node>(e).terms) {
                auto a = primitive(t);
                if (!a) return {};
                terms.push_back(*a);
            }
            return S::make_addition(std::move(terms));
        }
        if (e.symtype() == type::function) return chain(e, 1);
        if (e.symtype() == type::multiply) {
            S multiplier = 1;
            const S* call = nullptr;
            for (const auto& t : get<product_node>(e).factors) {
                if (t.symtype() == type::function && t.contains_variable(x, ctx.config.max_depth)) {
                    if (call) return {};
                    call = &t;
                } else multiplier = multiplier * t;
            }
            if (call) return chain(*call, multiplier);
        }
        if (e.symtype() == type::divide) {
            const auto& q = get<divide_node>(e);
            if (!q.denominator.contains_variable(x, ctx.config.max_depth)) {
                if (auto a = primitive(q.numerator)) return *a / q.denominator;
                return {};
            }
            const auto& v = get<var_node>(x);
            if (q.denominator.structurally_equal(x) && !v.subscript && ctx.positive_.contains(v.name)
                && !q.numerator.contains_variable(x, ctx.config.max_depth))
                return q.numerator * S::function("ln", {x});
        }
        auto p = poly(e);
        if (!p) return {};
        std::vector<S> terms;
        for (const auto& [k, a] : *p) {
            if (k == INT64_MAX) return {};
            terms.push_back(k ? (a / S(k + 1)) * S::power(x, k + 1) : a * x);
        }
        if (terms.empty()) return S(0);
        return S::make_addition(std::move(terms));
    }

public:
    integrator(const context& c, const S& variable) : ctx(c), x(variable) {}

    static S definite(context local, const S& e, const S& x, const S& lo, const S& hi) {
        if (x.symtype() != type::variable) throw std::invalid_argument("integrate: expected a variable");
        const auto& v = get<var_node>(x);
        if (!v.subscript) local.positive_.erase(v.name);
        return integrator(local, x).run(e, &lo, &hi);
    }

    S run(const S& e, const S* lo = nullptr, const S* hi = nullptr) const {
        auto formal = lo ? S::integral(e, x, *lo, *hi) : S::integral(e, x);
        if (lo && !entire(ctx.has_bodies_ ? ctx.expand_calls(e) : e, 0)) return formal;
        auto a = primitive(ctx.simplify(e));
        if (!a) return formal;
        auto F = ctx.simplify(*a);
        if (!lo) return F;
        return ctx.simplify(F.substitute(x, *hi) - F.substitute(x, *lo));
    }
};

S context::integrate(const S& e, const S& x) const {
    return integrator(*this, x).run(e);
}

S context::integrate(const S& e, const S& x, const S& lo, const S& hi) const {
    return integrator::definite(*this, e, x, lo, hi);
}

S S::integrate(const S& x) const { return context{}.integrate(*this, x); }
S S::integrate(const S& x, const S& lo, const S& hi) const {
    return context{}.integrate(*this, x, lo, hi);
}
} // namespace scl2::sym
