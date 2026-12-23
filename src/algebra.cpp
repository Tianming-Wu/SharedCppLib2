#include "symmath.hpp"

namespace scl2::sym {
namespace {
using S = symobject;
using Q = num::rational64;
using P = polynomial_coefficients;
using list = std::vector<S>;

// Binary powering works on both distributed expressions and sparse polynomials.
// Avoid multiplying by the identity or squaring once past the requested power.
template<class T, class Multiply>
T positive_power(T base, int64_t n, Multiply multiply) {
    std::optional<T> result;
    for (; n; n >>= 1) {
        if (n & 1) result = result ? multiply(*result, base) : base;
        if (n > 1) base = multiply(base, base);
    }
    return std::move(*result);
}

bool zero(const S& e) { return e.exact_value() == 0; }
} // namespace

// One operation owns its entire work budget, including both operands of divmod.
class algebra {
    const context& ctx;
    size_t remaining;

    void check_terms(size_t n) const {
        if (n > ctx.config.max_terms) throw std::length_error("algebra: term limit exceeded");
    }

    void charge(size_t a, size_t b) {
        if (a && b > remaining / a) throw std::length_error("algebra: product budget exceeded");
        remaining -= a * b;
    }

    template<class Node>
    static const Node& get(const S& e) {
        return *std::get<std::shared_ptr<const Node>>(e.m_value);
    }

    static S sum(list terms) {
        if (terms.empty()) return 0;
        if (terms.size() == 1) return std::move(terms.front());
        return S::make_addition(std::move(terms));
    }

    static std::span<const S> terms(const S& e) {
        if (e.symtype() == type::add) return get<sum_node>(e).terms;
        return {&e, 1};
    }

    S times(const S& a, const S& b) const {
        const auto u = a.exact_value(), v = b.exact_value();
        if (u && v) return *u * *v;
        if (u == 1) return b;
        if (v == 1) return a;
        return ctx.simplify(a * b);
    }

    // Limit temporary products as well as the number of surviving terms.
    S distribute(const S& a, const S& b) {
        auto left = terms(a), right = terms(b);
        charge(left.size(), right.size());
        list batch;
        const size_t count = left.size() * right.size();
        const size_t capacity = (std::min)(count, size_t(1024));
        batch.reserve(capacity);
        S result(0);
        auto flush = [&] {
            if (batch.empty()) return;
            auto chunk = sum(std::move(batch));
            result = ctx.simplify(zero(result) ? chunk : result + chunk);
            check_terms(terms(result).size());
            batch.clear();
        };
        for (const auto& x : left) {
            for (const auto& y : right) {
                batch.push_back(x * y);
                if (batch.size() == capacity) flush();
            }
        }
        flush();
        return result;
    }

    // Order the displayed expansion by descending total degree. This order
    // is local to expand(), so structural comparison stays independent of it.
    static uint64_t grade(const S& e) {
        switch (e.symtype()) {
        case type::integer: case type::fraction: case type::floatpoint: case type::constant:
            return 0;
        case type::power: {
            const auto& p = get<power_node>(e);
            auto n = p.exponent.exact_value();
            if (n && n->is_integer() && n->numerator() > 0)
                return static_cast<uint64_t>(n->numerator());
            return 1;
        }
        case type::multiply: {
            uint64_t degree = 0;
            for (const auto& factor : get<product_node>(e).factors) {
                auto n = grade(factor);
                if (n > UINT64_MAX - degree) return UINT64_MAX;
                degree += n;
            }
            return degree;
        }
        default: return 1;
        }
    }

    S expand_node(const S& e, int depth) {
        if (depth > ctx.config.max_depth) throw std::runtime_error("expand: max depth exceeded");
        switch (e.symtype()) {
        case type::add: {
            list out;
            for (const auto& t : get<sum_node>(e).terms) {
                auto expanded = expand_node(t, depth + 1);
                auto part = terms(expanded);
                if (part.size() > ctx.config.max_terms - out.size())
                    throw std::length_error("expand: term limit exceeded");
                out.insert(out.end(), part.begin(), part.end());
            }
            return ctx.simplify(sum(std::move(out)));
        }
        case type::multiply: {
            const auto& fs = get<product_node>(e).factors;
            if (fs.empty()) return 1;
            auto result = expand_node(fs.front(), depth + 1);
            for (size_t i = 1; i < fs.size(); ++i)
                result = distribute(result, expand_node(fs[i], depth + 1));
            return result;
        }
        case type::power: {
            const auto& p = get<power_node>(e);
            auto n = p.exponent.exact_value();
            if (!n || !n->is_integer() || n->numerator() <= 0) return e;
            if (p.base.symtype() != type::add && p.base.symtype() != type::multiply
                && p.base.symtype() != type::power) return e;
            return positive_power(expand_node(p.base, depth + 1), n->numerator(),
                [&](const S& a, const S& b) { return distribute(a, b); });
        }
        case type::none: throw std::invalid_argument("expand: empty expression");
        default: return e; // Function calls and symbolic quotients are atomic.
        }
    }

    void accumulate(P& out, int64_t degree, S term) const {
        if (zero(term)) return;
        auto [it, inserted] = out.try_emplace(degree, std::move(term));
        if (inserted) {
            check_terms(out.size());
            return;
        }
        auto a = it->second.exact_value(), b = term.exact_value();
        it->second = a && b ? S(*a + *b) : ctx.simplify(it->second + term);
        if (zero(it->second)) out.erase(it);
    }

    P multiply(const P& a, const P& b) {
        charge(a.size(), b.size());
        P result;
        for (const auto& [i, u] : a) {
            for (const auto& [j, v] : b) {
                if (i > INT64_MAX - j) throw std::overflow_error("polynomial degree overflow");
                accumulate(result, i + j, times(u, v));
            }
        }
        return result;
    }

    P polynomial(const S& e, const S& x, int depth) {
        if (depth > ctx.config.max_depth) throw std::runtime_error("collect: max depth exceeded");
        const int budget = ctx.config.max_depth - depth;
        if (e.symtype() == type::none) throw std::invalid_argument("collect: empty expression");
        if (zero(e)) return {};
        check_terms(1);
        if (e.structurally_equal(x)) return {{1, 1}};
        // Preserve independent coefficients, including functions and factored sums.
        if (!e.contains_variable(x, budget)) return {{0, e}};
        switch (e.symtype()) {
        case type::add: {
            P result;
            for (const auto& term : get<sum_node>(e).terms)
                for (auto& [i, value] : polynomial(term, x, depth + 1))
                    accumulate(result, i, std::move(value));
            return result;
        }
        case type::multiply: {
            P result{{0, 1}};
            for (const auto& f : get<product_node>(e).factors) {
                auto next = polynomial(f, x, depth + 1);
                // A surviving zero factor may carry a domain restriction, e.g. 0*(1/y).
                if (next.empty()) next.emplace(0, 0);
                result = multiply(result, next);
                if (result.empty()) result.emplace(0, 0);
            }
            if (result.size() == 1 && zero(result.begin()->second)) result.clear();
            return result;
        }
        case type::divide: {
            const auto& q = get<divide_node>(e);
            if (q.denominator.contains_variable(x, budget - 1)) break;
            auto result = polynomial(q.numerator, x, depth + 1);
            if (result.empty()) result.emplace(0, 0); // retain the denominator's domain
            for (auto& [i, value] : result) value = ctx.simplify(value / q.denominator);
            return result;
        }
        case type::power: {
            const auto& p = get<power_node>(e);
            auto n = p.exponent.exact_value();
            if (!n || !n->is_integer() || n->numerator() <= 0) break;
            if (p.base.structurally_equal(x)) return {{n->numerator(), 1}};
            return positive_power(polynomial(p.base, x, depth + 1), n->numerator(),
                [&](const P& a, const P& b) { return multiply(a, b); });
        }
        default: break;
        }
        throw std::domain_error("expression is not polynomial in the requested variable");
    }

public:
    explicit algebra(const context& c) : ctx(c), remaining(c.config.max_products) {}

    S expand(const S& e) {
        auto result = expand_node(ctx.simplify(e), 0);
        check_terms(terms(result).size());
        if (result.symtype() != type::add) return result;
        auto ordered = get<sum_node>(result).terms;
        std::stable_sort(ordered.begin(), ordered.end(), [](const S& a, const S& b) {
            return grade(a) > grade(b);
        });
        return sum(std::move(ordered));
    }

    P coefficients(const S& e, const S& x) {
        if (x.symtype() != type::variable) throw std::invalid_argument("collect: expected a variable");
        return polynomial(ctx.simplify(e), x, 0);
    }

    static S rebuild(const P& poly, const S& x) {
        list terms;
        terms.reserve(poly.size());
        for (const auto& [i, c] : poly) {
            if (!i) terms.push_back(c);
            else {
                auto power = i == 1 ? x : S::power(x, i);
                terms.push_back(c.exact_value() == 1 ? power : c * power);
            }
        }
        return sum(std::move(terms));
    }

    P rational_coefficients(const S& e, const S& x) {
        auto result = coefficients(e, x);
        for (const auto& [i, c] : result)
            if (!c.exact_value()) throw std::domain_error("expected rational polynomial coefficients");
        return result;
    }

    // Reduce in-place. The Euclidean algorithm does not need to retain the quotient.
    void divide(P& remainder, const P& divisor, P* quotient = nullptr) {
        if (divisor.empty()) throw std::domain_error("division by the zero polynomial");
        const auto& [degree, leading] = *divisor.begin();
        while (!remainder.empty() && remainder.begin()->first >= degree) {
            charge(1, divisor.size());
            auto shift = remainder.begin()->first - degree;
            Q factor = *remainder.begin()->second.exact_value() / *leading.exact_value();
            if (quotient) {
                quotient->emplace(shift, factor);
                check_terms(quotient->size());
            }
            // Cancel the leading coefficient exactly. Degrees strictly decrease.
            remainder.erase(remainder.begin());
            for (const auto& [i, c] : divisor) {
                if (i == degree) continue;
                auto key = shift + i;
                auto it = remainder.find(key);
                Q before = it == remainder.end() ? Q(0) : *it->second.exact_value();
                Q after = before - factor * *c.exact_value();
                if (after == 0) remainder.erase(key);
                else remainder.insert_or_assign(key, S(after));
                check_terms(remainder.size());
            }
        }
    }

    polynomial_division divmod(const S& a, const S& b, const S& x) {
        auto remainder = rational_coefficients(a, x);
        auto divisor = rational_coefficients(b, x);
        P quotient;
        divide(remainder, divisor, &quotient);
        return {rebuild(quotient, x), rebuild(remainder, x)};
    }

    S gcd(const S& a, const S& b, const S& x) {
        auto u = rational_coefficients(a, x);
        auto v = rational_coefficients(b, x);
        while (!v.empty()) {
            divide(u, v);
            u.swap(v);
        }
        if (u.empty()) return 0;
        const Q leading = *u.begin()->second.exact_value();
        for (auto& [i, c] : u) c = *c.exact_value() / leading;
        return rebuild(u, x);
    }
};

S context::expand(const S& e) const { return algebra(*this).expand(e); }
P context::coefficients(const S& e, const S& x) const { return algebra(*this).coefficients(e, x); }
S context::collect(const S& e, const S& x) const { return algebra::rebuild(coefficients(e, x), x); }
polynomial_division context::divmod(const S& a, const S& b, const S& x) const {
    return algebra(*this).divmod(a, b, x);
}
S context::polynomial_gcd(const S& a, const S& b, const S& x) const {
    return algebra(*this).gcd(a, b, x);
}
S S::expand() const { return context{}.expand(*this); }
S S::collect(const S& x) const { return context{}.collect(*this, x); }

} // namespace scl2::sym
