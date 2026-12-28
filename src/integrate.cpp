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

    size_t remaining;
    struct step { const char* name; int sign; };

    static step next(std::string_view name) {
        if (name == "sin") return {"cos", -1};
        if (name == "cos") return {"sin", 1};
        if (name == "exp") return {"exp", 1};
        if (name == "sinh") return {"cosh", 1};
        if (name == "cosh") return {"sinh", 1};
        return {};
    }

    static bool elementary(const function_node& f) {
        return f.args.size() == 1 && !f.subscript && !f.superscript && next(f.name).name;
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

    // Each step integrates the function and lowers the monomial degree by one.
    // Account for all generated terms before iterating over a sparse high power.
    std::optional<S> parts(const function_node& f, const polynomial_coefficients& p,
                           num::rational64 slope) {
        size_t count = 0;
        for (const auto& [degree, coefficient] : p) {
            if (static_cast<uint64_t>(degree) >= remaining - count) return {};
            count += static_cast<size_t>(degree) + 1;
        }
        remaining -= count;
        std::vector<S> terms;
        terms.reserve(count);
        try {
            for (const auto& [degree, coefficient] : p) {
                std::string_view name = f.name;
                S c = coefficient;
                for (auto k = degree;; --k) {
                    auto [primitive, sign] = next(name);
                    name = primitive;
                    c = ctx.simplify(c * S(num::rational64(sign) / slope));
                    S term = c * S::function(primitive, f.args);
                    if (k) term = term * (k == 1 ? x : S::power(x, k));
                    terms.push_back(std::move(term));
                    if (!k) break;
                    c = ctx.simplify(c * S(-k));
                }
            }
            return ctx.simplify(S::make_addition(std::move(terms)));
        } catch (const std::overflow_error&) {
            return {};
        }
    }

    // Match multiplier = c * u' by comparing sparse coefficients.
    std::optional<S> chain(const S& call, const S& multiplier) {
        const auto& f = get<function_node>(call);
        if (!elementary(f)) return {};
        auto u = poly(f.args.front());
        if (!u || u->empty()) return {};
        auto p = poly(multiplier);
        if (!p || p->empty()) return {};
        if (u->begin()->first == 1 && p->begin()->first > 0) {
            auto slope = u->begin()->second.exact_value();
            if (!slope || !slope->numerator()) return {};
            return parts(f, *p, *slope);
        }
        auto d = poly(ctx.differentiate(f.args.front(), x));
        if (!d || d->size() != p->size()) return {};
        auto lead = d->begin()->second.exact_value();
        if (!lead || !lead->numerator()) return {};
        S c = ctx.simplify(p->begin()->second / S(*lead));
        for (const auto& [k, a] : *d)
            if (!p->contains(k) || !ctx.simplify(c * a).structurally_equal(p->at(k))) return {};
        auto [name, sign] = next(f.name);
        return c * S(sign) * S::function(name, f.args);
    }

    using Q = num::rational64;

    // The exclusions include removable holes from the original input.
    bool regular(const rational_form& form, Q a, Q b) const {
        if (b < a) std::swap(a, b);
        for (const auto& condition : form.nonzero) {
            auto roots = ctx.solve_real(condition, x);
            if (roots.kind != solution_kind::finite) return false;
            for (const auto& root : roots.roots) {
                auto r = root.exact_value();
                if (!r || (a <= *r && *r <= b)) return false;
            }
        }
        return true;
    }

    // A proper fraction over a monic positive quadratic. Split off D'/D,
    // then complete the square for the remaining constant numerator.
    std::optional<S> quadratic(const rational_form& form) const {
        auto d = ctx.coefficients(form.denominator, x);
        if (d.empty() || d.begin()->first != 2) return {};
        auto n = ctx.coefficients(form.numerator, x);
        auto coeff = [](const polynomial_coefficients& p, int k) {
            return p.contains(k) ? p.at(k).exact_value().value() : Q(0);
        };
        Q h = coeff(d, 1) / 2;
        Q delta = coeff(d, 0) - h * h;
        if (delta <= 0) return {};
        Q c = coeff(n, 1) / 2, r = coeff(n, 0) - 2 * c * h;
        S result = 0;
        if (c != 0) result = S(c) * S::function("ln", {form.denominator});
        if (r != 0) {
            S scale = ctx.simplify(S::function("sqrt", {delta}));
            result = result + (S(r) / scale) * S::function("arctan", {(x + S(h)) / scale});
        }
        return result;
    }

    std::optional<S> rational(const S& e, const S* lo, const S* hi) {
        try {
            auto f = ctx.apart(e, x);
            if (lo && !f.remainder.nonzero.empty()) {
                auto a = ctx.simplify(*lo).exact_value(), b = ctx.simplify(*hi).exact_value();
                if (!a || !b || !regular(f.remainder, *a, *b)) return {};
            }
            auto poly_part = primitive(f.polynomial);
            if (!poly_part) return {};
            std::vector<S> terms{*poly_part};
            const auto& v = get<var_node>(x);
            bool positive = !v.subscript && ctx.positive_.contains(v.name);
            bool real = lo || positive || (!v.subscript && ctx.real_.contains(v.name));
            for (const auto& [c, root, k] : f.poles) {
                S base = root == 0 ? x : x - S(root);
                if (k == 1) {
                    if (!real) return {};
                    if (!positive || root > 0) base = S::function("abs", {base});
                    terms.push_back(S(c) * S::function("ln", {base}));
                } else {
                    terms.push_back(S(c / (1 - k)) / (k == 2 ? base : S::power(base, k - 1)));
                }
            }
            if (f.remainder.numerator.exact_value() != 0) {
                auto rest = quadratic(f.remainder);
                if (!rest) return {};
                terms.push_back(*rest);
            }
            return ctx.simplify(S::make_addition(std::move(terms)));
        } catch (const std::domain_error&) {
            return {};
        } catch (const std::overflow_error&) {
            return {};
        } catch (const std::length_error&) {
            return {};
        }
    }

    std::optional<S> primitive(const S& e) {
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
    integrator(const context& c, const S& variable) : ctx(c), x(variable), remaining(c.config.max_terms) {}

    static S definite(context local, const S& e, const S& x, const S& lo, const S& hi) {
        if (x.symtype() != type::variable) throw std::invalid_argument("integrate: expected a variable");
        const auto& v = get<var_node>(x);
        if (!v.subscript) local.positive_.erase(v.name);
        return integrator(local, x).run(e, &lo, &hi);
    }

    S run(const S& e, const S* lo = nullptr, const S* hi = nullptr) {
        auto formal = lo ? S::integral(e, x, *lo, *hi) : S::integral(e, x);
        std::optional<S> a;
        if (!lo || entire(ctx.has_bodies_ ? ctx.expand_calls(e) : e, 0))
            a = primitive(ctx.simplify(e));
        if (!a) a = rational(e, lo, hi);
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
