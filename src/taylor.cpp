#include "symmath.hpp"

namespace scl2::sym {
namespace {
using S = symobject;
using Q = num::rational64;
using Series = std::vector<Q>;
}

// Coefficient k stores f^(k)(center)/k!. All operations truncate before
// forming higher coefficients, including intermediate products and powers.
class taylor_builder {
    const context& ctx;
    const S& x;
    Q center;
    size_t width, remaining;

    template<class T> static const T& get(const S& e) {
        return *std::get<std::shared_ptr<const T>>(e.m_value);
    }

    void charge(size_t count = 1) {
        if (count > remaining) throw std::length_error("taylor: work budget exceeded");
        remaining -= count;
    }

    Series constant(Q c) {
        charge(width);
        Series a(width);
        a[0] = c;
        return a;
    }

    Series multiply(const Series& a, const Series& b) {
        auto result = constant(0);
        for (size_t i = 0; i < width; ++i) {
            if (a[i] == 0) continue;
            charge(width - i);
            for (size_t j = 0; j < width - i; ++j)
                if (b[j] != 0) result[i+j] = result[i+j] + a[i] * b[j];
        }
        return result;
    }

    Series divide(Series a, const Series& b) {
        if (b[0] == 0) throw std::domain_error("taylor: zero denominator at center");
        for (size_t k = 0; k < width; ++k) {
            charge(k + 1);
            for (size_t j = 1; j <= k; ++j) a[k] = a[k] - b[j] * a[k-j];
            a[k] = a[k] / b[0];
        }
        return a;
    }

    Series power(Series base, int64_t exponent) {
        if (exponent <= 0 && base[0] == 0)
            throw std::domain_error("taylor: undefined power at center");
        if (exponent < 0) base = divide(constant(1), base);
        auto result = constant(1);
        auto n = exponent < 0 ? uint64_t(0) - uint64_t(exponent) : uint64_t(exponent);
        for (; n; n >>= 1) {
            if (n & 1) result = multiply(result, base);
            if (n > 1) base = multiply(base, base);
        }
        return result;
    }

    // Coefficient k-1 of a' * b, divided by k.
    Q chain(const Series& a, const Series& b, size_t k) {
        charge(k);
        Q sum = 0;
        for (size_t j = 1; j <= k; ++j)
            if (a[j] != 0 && b[k-j] != 0) sum = sum + a[j] * b[k-j] * Q(j);
        return sum / Q(k);
    }

    Series function(std::string_view name, const Series& a) {
        if (name == "sqrt" && a[0] > 0) {
            auto root = ctx.simplify(S::function("sqrt", {a[0]})).exact_value();
            if (!root) throw std::domain_error("taylor: irrational square root at center");
            auto y = constant(*root);
            for (size_t k = 1; k < width; ++k) {
                charge(k);
                Q r = a[k];
                for (size_t j = 1; j < k; ++j) r = r - y[j] * y[k-j];
                y[k] = r / (2 * y[0]);
            }
            return y;
        }
        if ((name == "ln" || name == "log") && a[0] == 1) {
            auto y = constant(0);
            // a y' = a'. No division by a[0] is needed here.
            for (size_t k = 1; k < width; ++k) {
                charge(k);
                Q r = 0;
                for (size_t j = 1; j < k; ++j) r = r + y[j] * a[k-j] * Q(j);
                y[k] = a[k] - r / Q(k);
            }
            return y;
        }
        if (a[0] != 0) throw std::domain_error("taylor: unsupported function value at center");
        if (name == "exp") {
            auto y = constant(1);
            for (size_t k = 1; k < width; ++k) y[k] = chain(a, y, k);
            return y;
        }
        if (name == "arctan" || name == "arcsin") {
            auto d = multiply(a, a);
            if (name == "arcsin") for (auto& c : d) c = -c;
            d[0] = 1;
            if (name == "arcsin") d = function("sqrt", d);
            auto inv = divide(constant(1), d);
            auto y = constant(0);
            for (size_t k = 1; k < width; ++k) y[k] = chain(a, inv, k);
            return y;
        }
        const bool hyperbolic = name == "sinh" || name == "cosh" || name == "tanh";
        if (!hyperbolic && name != "sin" && name != "cos" && name != "tan")
            throw std::domain_error("taylor: unsupported function");
        auto s = constant(0), c = constant(1);
        for (size_t k = 1; k < width; ++k) {
            s[k] = chain(a, c, k);
            auto v = chain(a, s, k);
            c[k] = hyperbolic ? v : -v;
        }
        if (name == "tan" || name == "tanh") return divide(std::move(s), c);
        if (name == "cos" || name == "cosh") return c;
        return s;
    }

public:
    taylor_builder(const context& c, const S& variable, Q point, size_t degree)
        : ctx(c), x(variable), center(point), width(degree + 1), remaining(c.config.max_products) {
        if (x.symtype() != type::variable) throw std::invalid_argument("taylor: expected a variable");
        if (degree >= c.config.max_terms || degree > INT64_MAX)
            throw std::length_error("taylor: degree exceeds term limit");
    }

    S polynomial(const Series& coefficients) const {
        auto base = center == 0 ? x : ctx.simplify(x - S(center));
        std::vector<S> terms;
        for (size_t i = 0; i < coefficients.size(); ++i) {
            auto c = coefficients[i];
            if (c == 0) continue;
            if (!i) terms.emplace_back(c);
            else terms.push_back(S(c) * (i == 1 ? base : S::power(base, int64_t(i))));
        }
        if (terms.empty()) return 0;
        return ctx.simplify(S::make_addition(std::move(terms)));
    }

    Series visit(const S& e, int depth = 0) {
        if (depth > ctx.config.max_depth) throw std::runtime_error("taylor: max depth exceeded");
        auto child = [&](const S& u) { return visit(u, depth + 1); };
        if (auto q = e.exact_value()) return constant(*q);
        if (e.structurally_equal(x)) {
            auto a = constant(center);
            if (width > 1) a[1] = 1;
            return a;
        }
        switch (e.symtype()) {
        case type::add: {
            auto a = constant(0);
            for (const auto& t : get<sum_node>(e).terms) {
                auto b = child(t);
                for (size_t k = 0; k < width; ++k) a[k] = a[k] + b[k];
            }
            return a;
        }
        case type::multiply: {
            auto a = constant(1);
            for (const auto& t : get<product_node>(e).factors) a = multiply(a, child(t));
            return a;
        }
        case type::divide: {
            const auto& q = get<divide_node>(e);
            return divide(child(q.numerator), child(q.denominator));
        }
        case type::power: {
            const auto& p = get<power_node>(e);
            if (p.exponent.contains_variable(x, ctx.config.max_depth - depth)) break;
            auto n = ctx.simplify(p.exponent).exact_value();
            if (!n || !n->is_integer()) break;
            return power(child(p.base), n->numerator());
        }
        case type::function: {
            const auto& f = get<function_node>(e);
            if (f.subscript || f.superscript || f.args.size() != 1) break;
            return function(f.name, child(f.args.front()));
        }
        default: break;
        }
        throw std::domain_error("taylor: unsupported expression");
    }
};

Series context::taylor_coefficients(const S& e, const S& x, size_t degree, Q center) const {
    taylor_builder builder(*this, x, center, degree);
    // Inspect original divisors before any cancellation.
    return builder.visit(has_bodies_ ? expand_calls(e) : e);
}

S context::taylor(const S& e, const S& x, size_t degree, Q center) const {
    auto coefficients = taylor_coefficients(e, x, degree, center);
    return taylor_builder(*this, x, center, degree).polynomial(coefficients);
}

S S::taylor(const S& x, size_t degree, Q center) const {
    return context{}.taylor(*this, x, degree, center);
}
} // namespace scl2::sym
