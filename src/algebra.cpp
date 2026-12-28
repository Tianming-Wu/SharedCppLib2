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
        return rebuild(monic_gcd(rational_coefficients(a, x), rational_coefficients(b, x)), x);
    }

private:
    // Helpers below operate only on sparse polynomials with exact Q coefficients.
    static Q coeff(const P& p, int64_t degree) {
        auto it = p.find(degree);
        return it == p.end() ? Q(0) : *it->second.exact_value();
    }

    static Q leading(const P& p) { return *p.begin()->second.exact_value(); }
    static bool constant(const P& p) { return p.empty() || p.begin()->first == 0; }
    static P one() { return {{0, 1}}; }

    static void normalize(P& p, Q divisor) {
        if (divisor != 1)
            for (auto& [i, c] : p) c = *c.exact_value() / divisor;
    }

    P monic_gcd(P u, P v) {
        if (constant(v) && !v.empty()) return one();
        if (constant(u) && !u.empty()) return one();
        while (!v.empty()) {
            divide(u, v);
            u.swap(v);
        }
        if (!u.empty()) normalize(u, leading(u));
        return u;
    }

    P exact_divide(P p, const P& divisor) {
        if (constant(divisor) && !divisor.empty()) {
            normalize(p, leading(divisor));
            return p;
        }
        P quotient;
        divide(p, divisor, &quotient);
        if (!p.empty()) throw std::logic_error("non-exact polynomial division");
        return quotient;
    }

    struct fraction { P n; P d = one(); };
    std::vector<P> exclusions;

    void exclude(P p) {
        if (p.empty()) throw std::domain_error("identically zero divisor");
        if (constant(p)) return;
        normalize(p, leading(p));
        // Repeated factors in different divisors need only one condition.
        for (const auto& existing : exclusions) {
            if (existing.size() != p.size()) continue;
            if (std::equal(existing.begin(), existing.end(), p.begin(), [](const auto& a, const auto& b) {
                return a.first == b.first && a.second.exact_value() == b.second.exact_value();
            })) return;
        }
        check_terms(exclusions.size() + 1);
        exclusions.push_back(std::move(p));
    }

    list conditions(const S& x) const {
        list result;
        for (const auto& p : exclusions) result.push_back(rebuild(p, x));
        return result;
    }

    fraction add_fractions(fraction a, fraction b) {
        // Build the least common denominator before adding, without canceling the sum.
        auto common = monic_gcd(a.d, b.d);
        auto left = exact_divide(a.d, common), right = exact_divide(b.d, common);
        auto n = multiply(a.n, right);
        for (const auto& [i, c] : multiply(b.n, left)) accumulate(n, i, c);
        return {std::move(n), multiply(a.d, right)};
    }

    fraction combine(const S& e, const S& x, int depth) {
        if (depth > ctx.config.max_depth) throw std::runtime_error("rational form: max depth exceeded");
        charge(1, 1);
        auto child = [&](const S& arg) { return combine(arg, x, depth + 1); };
        if (auto q = e.exact_value()) return {*q == 0 ? P{} : P{{0, *q}}};
        if (e.structurally_equal(x)) return {{{1, 1}}};
        switch (e.symtype()) {
        case type::add: {
            fraction result;
            for (const auto& t : get<sum_node>(e).terms)
                result = add_fractions(std::move(result), child(t));
            return result;
        }
        case type::multiply: {
            fraction result{one()};
            for (const auto& f : get<product_node>(e).factors) {
                auto b = child(f);
                result = {multiply(result.n, b.n), multiply(result.d, b.d)};
            }
            return result;
        }
        case type::divide: {
            const auto& q = get<divide_node>(e);
            auto a = child(q.numerator);
            auto b = child(q.denominator);
            exclude(b.n);
            return {multiply(a.n, b.d), multiply(a.d, b.n)};
        }
        case type::power: {
            const auto& p = get<power_node>(e);
            auto a = child(p.base);
            auto exponent = child(p.exponent);
            if (!constant(exponent.n) || !constant(exponent.d))
                throw std::domain_error("expected constant exponent");
            auto q = coeff(exponent.n, 0) / leading(exponent.d);
            if (!q.is_integer()) throw std::domain_error("expected integer exponent");
            auto k = q.numerator();
            if (k <= 0) exclude(a.n); // 0^0 is not assigned a value
            if (!k) return {one()};
            if (k == INT64_MIN) throw std::overflow_error("exponent magnitude exceeds int64");
            if (k < 0) { std::swap(a.n, a.d); k = -k; }
            auto pow = [&](P base) {
                return positive_power(std::move(base), k,
                    [&](const P& u, const P& v) { return multiply(u, v); });
            };
            return {pow(std::move(a.n)), pow(std::move(a.d))};
        }
        default:
            throw std::domain_error("expected a univariate rational expression");
        }
    }

    fraction parse(const S& input, const S& x, bool equation) {
        if (x.symtype() != type::variable) throw std::invalid_argument("expected a variable");
        // Walk original quotients before run() could discard a domain condition.
        auto e = ctx.has_bodies_ ? ctx.expand_calls(input) : input;
        if (equation && e.symtype() == type::function) {
            const auto& f = get<function_node>(e);
            if (f.name == "eq" && !f.subscript && !f.superscript) e = f.args[0] - f.args[1];
        }
        return combine(e, x, 0);
    }

    static int64_t denominator_lcm(const P& p, int64_t scale = 1) {
        for (const auto& [i, c] : p) {
            auto d = c.exact_value()->denominator();
            scale = (Q(scale / std::gcd(scale, d)) * d).numerator();
        }
        return scale;
    }

    // Choose relatively prime integer coefficients across numerator and denominator.
    static void primitive(P& n, P& d) {
        auto scale = denominator_lcm(n, denominator_lcm(d));
        for (auto* p : {&n, &d}) normalize(*p, Q(1, scale));
        uint64_t content = 0;
        for (auto* p : {&n, &d}) {
            for (const auto& [i, c] : *p) {
                const int64_t v = c.exact_value()->numerator();
                content = std::gcd(content, v < 0 ? 0 - uint64_t(v) : uint64_t(v));
            }
        }
        const Q divisor = content > INT64_MAX ? Q(INT64_MIN) :
            Q(leading(d).numerator() < 0 ? -int64_t(content) : int64_t(content));
        normalize(n, divisor);
        normalize(d, divisor);
    }

public:
    rational_form form(const S& input, const S& x, bool cancel) {
        auto [n, d] = parse(input, x, false);
        if (cancel) {
            const auto g = monic_gcd(n, d);
            n = exact_divide(std::move(n), g);
            d = exact_divide(std::move(d), g);
        }
        primitive(n, d);
        check_terms(n.size());
        check_terms(d.size());
        return {x, rebuild(n, x), rebuild(d, x), conditions(x)};
    }

private:
    static P linear(Q root) {
        P result{{1, 1}};
        if (root != 0) result.emplace(0, -root);
        return result;
    }

    std::vector<int64_t> divisors(int64_t n) {
        if (n == INT64_MIN) throw std::overflow_error("factor: magnitude exceeds int64");
        if (n < 0) n = -n;
        std::vector<int64_t> values;
        for (int64_t i = 1; i <= n / i; ++i) {
            charge(1, 1);
            if (n % i) continue;
            values.push_back(i);
            if (i != n / i) values.push_back(n / i);
        }
        return values;
    }

    // For a monic quadratic x^2 + bx + c, roots are center +/- sqrt(delta).
    static std::pair<Q,Q> quadratic(const P& p) {
        const Q center = coeff(p, 1) / -2;
        return {center, center * center - coeff(p, 0)};
    }

    S radical(Q delta) const {
        return ctx.simplify(S::function("sqrt", {S(delta)}));
    }

    std::optional<Q> rational_root(const P& p) {
        const int64_t degree = p.begin()->first;
        if (degree == 1) return -coeff(p, 0);
        if (degree == 2) {
            auto [center, delta] = quadratic(p);
            if (delta.numerator() < 0) return {};
            if (auto r = radical(delta).exact_value()) return center + *r;
            return {};
        }
        // Clear denominators to apply the rational root theorem. Try small
        // candidates first and count both trial divisions and evaluations.
        auto scale = denominator_lcm(p);
        auto nums = divisors((coeff(p, 0) * scale).numerator());
        auto dens = divisors(scale);
        for (auto n : nums) for (auto d : dens) {
            charge(1, 1);
            if (std::gcd(n, d) != 1) continue;
            for (auto candidate : {Q(n,d), Q(-n,d)}) {
                charge(1, p.size());
                Q value(0);
                int64_t last = degree;
                for (const auto& [i, c] : p) {
                    value = value * candidate.pow(last - i) + *c.exact_value();
                    last = i;
                }
                if (value == 0) return candidate;
            }
        }
        return {};
    }

    // Strip x^k without k long divisions, then take rational roots with multiplicity.
    template<class Emit>
    void split(P& p, Emit emit) {
        const auto low = p.rbegin()->first;
        if (low) {
            P shifted;
            for (const auto& [i, c] : p) shifted.emplace(i - low, c);
            p.swap(shifted);
            emit(Q(0), low);
        }
        while (!constant(p)) {
            auto root = rational_root(p);
            if (!root) break;
            auto divisor = linear(*root);
            int64_t multiplicity = 0;
            while (!constant(p)) {
                P rest = p, quotient;
                divide(rest, divisor, &quotient);
                if (!rest.empty()) break;
                p.swap(quotient);
                ++multiplicity;
            }
            if (!multiplicity) throw std::logic_error("factor: inconsistent root");
            emit(*root, multiplicity);
        }
    }

    P repeated_part(const P& p) {
        P derivative;
        for (const auto& [i, c] : p)
            if (i) derivative.emplace(i - 1, *c.exact_value() * i);
        return monic_gcd(p, std::move(derivative));
    }

    // Separate the residual factors by multiplicity. This does not claim
    // that every square-free factor is irreducible over Q.
    void square_free(P p, list& factors, const S& x) {
        if (constant(p)) return;
        auto repeated = repeated_part(p);
        auto distinct = exact_divide(std::move(p), repeated);
        for (int64_t k = 1; !constant(distinct); ++k) {
            auto common = monic_gcd(distinct, repeated);
            auto layer = exact_divide(std::move(distinct), common);
            if (!constant(layer)) {
                auto f = rebuild(layer, x);
                factors.push_back(k == 1 ? f : S::power(f, k));
            }
            repeated = exact_divide(std::move(repeated), common);
            distinct = std::move(common);
        }
    }

public:
    S factor(const S& e, const S& x) {
        auto p = rational_coefficients(e, x);
        if (constant(p)) return rebuild(p, x);
        Q scale = leading(p);
        normalize(p, scale);
        list factors;
        if (scale != 1) factors.emplace_back(scale);
        split(p, [&](Q r, int64_t k) {
            auto f = rebuild(linear(r), x);
            factors.push_back(k == 1 ? f : S::power(f, k));
        });
        square_free(std::move(p), factors, x);
        if (factors.size() == 1) return factors.front();
        S result;
        result.m_value = std::make_shared<const product_node>(product_node{std::move(factors)});
        return result;
    }

    partial_fractions apart(const S& e, const S& x) {
        auto [n, d] = parse(e, x, false);
        auto g = monic_gcd(n, d);
        n = exact_divide(std::move(n), g);
        d = exact_divide(std::move(d), g);
        auto scale = leading(d);
        normalize(n, scale);
        normalize(d, scale);
        P polynomial;
        divide(n, d, &polynomial);
        partial_fractions result;
        result.polynomial = rebuild(polynomial, x);
        auto factors = d;
        split(factors, [&](Q root, int64_t order) {
            if (static_cast<uint64_t>(order) > remaining)
                throw std::length_error("apart: pole order exceeds work budget");
            auto divisor = linear(root);
            auto other = d;
            for (int64_t j = 0; j < order; ++j)
                other = exact_divide(std::move(other), divisor);
            // D = (x-r)^k H. Subtract N(r)/H(r) times H before peeling off x-r.
            P h = other;
            divide(h, divisor);
            for (auto k = order; k > 0; --k) {
                P residue = n;
                divide(residue, divisor);
                Q c = coeff(residue, 0) / coeff(h, 0);
                if (c != 0) {
                    check_terms(result.poles.size() + 1);
                    result.poles.push_back({c, root, k});
                    charge(1, other.size());
                    for (const auto& [i, a] : other) {
                        Q v = coeff(n, i) - c * *a.exact_value();
                        if (v == 0) n.erase(i);
                        else n.insert_or_assign(i, S(v));
                        check_terms(n.size());
                    }
                }
                n = exact_divide(std::move(n), divisor);
            }
            d = std::move(other);
        });
        result.remainder = {x, rebuild(n, x), rebuild(d, x), conditions(x)};
        return result;
    }

    real_solutions solve(const S& e, const S& x) {
        auto p = parse(e, x, true).n;
        real_solutions result;
        result.nonzero = conditions(x);
        const auto& variable = get<var_node>(x);
        result.positive_only = !variable.subscript && ctx.positive_.contains(variable.name);
        if (p.empty()) {
            result.kind = solution_kind::all_in_domain;
            return result;
        }
        normalize(p, leading(p));
        // Remove repeated roots first. A single gcd per exclusion then rejects
        // even irrational poles exactly, without evaluating any approximate roots.
        if (!exclusions.empty() && !constant(p)) {
            auto repeated = repeated_part(p);
            p = exact_divide(std::move(p), repeated);
            for (const auto& forbidden : exclusions) {
                if (constant(p)) break;
                auto holes = monic_gcd(p, forbidden);
                p = exact_divide(std::move(p), holes);
            }
        }
        split(p, [&](Q root, int64_t) {
            if (!result.positive_only || root.numerator() > 0) result.roots.emplace_back(root);
        });
        if (constant(p)) return result;
        if (p.begin()->first > 2 && exclusions.empty()) {
            auto repeated = repeated_part(p);
            p = exact_divide(std::move(p), repeated);
        }
        if (p.begin()->first != 2) {
            result.kind = solution_kind::unresolved;
            result.residual = rebuild(p, x);
            return result;
        }
        auto [center, delta] = quadratic(p);
        if (delta.numerator() < 0) return result;
        auto offset = radical(delta);
        // Rational roots were already removed. The sign of the constant term
        // distinguishes equal signs from opposite signs for this irrational pair.
        const bool opposite = coeff(p, 0).numerator() < 0;
        if (!result.positive_only || (!opposite && center.numerator() > 0))
            result.roots.push_back(ctx.simplify(S(center) - offset));
        if (!result.positive_only || opposite || center.numerator() > 0)
            result.roots.push_back(ctx.simplify(S(center) + offset));
        return result;
    }
};
S rational_form::expression() const {
    return denominator.exact_value() == 1 ? numerator : numerator / denominator;
}

Q rational_form::at(Q point) const {
    auto value = [&](const S& p) {
        return p.substitute(variable, S(point)).run().exact_value().value();
    };
    for (const auto& condition : nonzero)
        if (value(condition) == 0) throw std::domain_error("point outside original domain");
    return value(numerator) / value(denominator);
}

S partial_fractions::expression() const {
    S result = polynomial;
    for (const auto& [c, r, k] : poles) {
        S base = r == 0 ? remainder.variable : remainder.variable - S(r);
        result = result + S(c) / (k == 1 ? base : S::power(base, k));
    }
    if (!zero(remainder.numerator)) result = result + remainder.expression();
    return result.run();
}

Q partial_fractions::at(Q point) const {
    Q result = remainder.at(point);
    result = result + polynomial.substitute(remainder.variable, S(point)).run().exact_value().value();
    for (const auto& [c, r, k] : poles) result = result + c / (point - r).pow(k);
    return result;
}

partial_fractions context::apart(const S& e, const S& x) const { return algebra(*this).apart(e, x); }
rational_form context::together(const S& e, const S& x) const { return algebra(*this).form(e, x, false); }
rational_form context::cancel(const S& e, const S& x) const { return algebra(*this).form(e, x, true); }
S context::factor(const S& e, const S& x) const { return algebra(*this).factor(e, x); }
real_solutions context::solve_real(const S& e, const S& x) const { return algebra(*this).solve(e, x); }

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
