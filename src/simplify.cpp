#include "symmath.hpp"

#include <map>
#include <unordered_map>

namespace scl2::sym {
namespace {
using expr = symobject;
using list = std::vector<expr>;
using I = int64_t;
using rational = num::rational64;

I add(I a, I b) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
        throw std::overflow_error("symmath: integer addition exceeds int64");
    return a + b;
}

// Integer comparisons only. No conversion to double even for large squares.
I floor_root(I n) {
    I lo = 0, hi = 3037000500;
    while (hi - lo > 1) {
        const I mid = (lo + hi) / 2;
        if (mid <= n / mid) lo = mid;
        else hi = mid;
    }
    return lo;
}
} // namespace

class simplifier {
    const context& ctx;
    const run_config& cfg;
    // Only input nodes enter the cache. The root owns their lifetime for this pass.
    // Retain depth so sharing cannot bypass max_depth on a longer path.
    struct cached_result { int depth; expr value; };
    mutable std::optional<std::unordered_map<const void*, cached_result>> cache;

    template<class Node>
    static const Node& get(const expr& e) {
        return *std::get<std::shared_ptr<const Node>>(e.m_value);
    }

    static I integer(const expr& e) { return std::get<I>(e.m_value); }
    static double floating(const expr& e) { return std::get<double>(e.m_value); }
    static bool is(const expr& e, I v) { return e.symtype() == type::integer && integer(e) == v; }
    static bool zero(const expr& e) {
        return is(e, 0) || (e.symtype() == type::floatpoint && floating(e) == 0);
    }

    static expr pack(list factors) {
        if (factors.empty()) return 1;
        if (factors.size() == 1) return std::move(factors.front());
        expr result;
        result.m_value = std::make_shared<const product_node>(product_node{std::move(factors)});
        return result;
    }

    static expr scale(rational coefficient, expr body) {
        if (coefficient.numerator() == coefficient.denominator()) return body;
        if (is(body, 1)) return expr(coefficient);
        list factors;
        factors.reserve(2);
        factors.emplace_back(coefficient);
        if (body.symtype() == type::multiply) {
            const auto& src = get<product_node>(body).factors;
            factors.insert(factors.end(), src.begin(), src.end());
        } else factors.push_back(std::move(body));
        return pack(std::move(factors));
    }

    // Flatten after recursion as well: reducing a child may expose another sum/product.
    list children(const list& src, type op, int depth) const {
        list result;
        result.reserve(src.size());
        for (const auto& child : src) {
            auto item = visit(child, depth + 1);
            if (item.symtype() != op) result.push_back(std::move(item));
            else {
                const auto& parts = op == type::add
                    ? get<sum_node>(item).terms
                    : get<product_node>(item).factors;
                result.insert(result.end(), parts.begin(), parts.end());
            }
        }
        return result;
    }

    struct less {
        bool operator()(const expr& a, const expr& b) const { return expr::compare(a, b) < 0; }
    };

    // Only discard a factor or a pair of opposite terms when its domain
    // is known. In particular 0*(1/x) must retain the hole at x = 0.
    static bool total(const expr& e) {
        switch (e.symtype()) {
        case type::integer: case type::fraction: case type::constant: case type::variable: return true;
        case type::floatpoint: return std::isfinite(floating(e));
        case type::complex: {
            const auto& c = get<complex_node>(e);
            return total(c.real) && total(c.imaginary);
        }
        case type::add:
            return std::ranges::all_of(get<sum_node>(e).terms, total);
        case type::multiply:
            return std::ranges::all_of(get<product_node>(e).factors, total);
        case type::power: {
            const auto& p = get<power_node>(e);
            return p.exponent.symtype() == type::integer && integer(p.exponent) > 0 && total(p.base);
        }
        case type::function: {
            const auto& f = get<function_node>(e);
            return !f.subscript && !f.superscript &&
                (f.name == "sin" || f.name == "cos" || f.name == "exp" ||
                 f.name == "sinh" || f.name == "cosh" ||
                 f.name == "abs" || f.name == "sqrt") && total(f.args.front());
        }
        default: return false;
        }
    }

    // Scalar products only. Never cancel a negative power against a positive one.
    expr product(list factors) const {
        rational coefficient(1);
        std::optional<double> approx;
        std::map<expr, I, less> powers;
        for (auto& f : factors) {
            if (auto value = f.exact_value()) {
                coefficient = coefficient * *value;
            } else if (f.symtype() == type::floatpoint) {
                approx = approx.value_or(1) * floating(f);
            } else {
                I exponent = 1;
                if (f.symtype() == type::power) {
                    const auto& p = get<power_node>(f);
                    if (p.exponent.symtype() == type::integer && integer(p.exponent) > 0) {
                        exponent = integer(p.exponent);
                        auto base = p.base;
                        f = std::move(base);
                    }
                }
                auto& count = powers[std::move(f)];
                count = add(count, exponent);
            }
        }
        if (approx && coefficient.denominator() == 1 && cfg.int_float == run_config::int_float_mode::merge_as_float) {
            *approx *= double(coefficient.numerator());
            coefficient = rational(1);
        }
        list out;
        if (approx && (*approx != 1 || (powers.empty() && coefficient.numerator() == coefficient.denominator())))
            out.emplace_back(*approx);
        while (!powers.empty()) {
            auto entry = powers.extract(powers.begin());
            auto& base = entry.key();
            I count = entry.mapped();
            if (base.symtype() == type::function) {
                const auto& fn = get<function_node>(base);
                if (fn.name == "sqrt" && !fn.subscript && !fn.superscript &&
                    fn.args[0].symtype() == type::integer && integer(fn.args[0]) > 0) {
                    coefficient = coefficient * rational(integer(fn.args[0])).pow(count / 2);
                    count %= 2;
                }
            }
            if (count == 1) out.push_back(std::move(base));
            else if (count > 1) out.push_back(expr::power(std::move(base), count));
        }
        if ((!coefficient.numerator() || (approx && *approx == 0)) && std::ranges::all_of(out, total))
            return 0;
        return scale(coefficient, pack(std::move(out)));
    }

    expr sum(list terms) const {
        std::map<expr, rational, less> groups;
        rational constant;
        I imaginary = 0;
        std::optional<double> approx;
        list out;
        for (auto& term : terms) {
            if (auto value = term.exact_value()) {
                constant = constant + *value;
                continue;
            }
            if (term.symtype() == type::floatpoint) {
                approx = approx.value_or(0) + floating(term);
                continue;
            }
            if (term.symtype() == type::complex) {
                const auto& c = get<complex_node>(term);
                if (cfg.fold_integer_complex && c.real.symtype() == type::integer &&
                    c.imaginary.symtype() == type::integer) {
                    constant = constant + rational(integer(c.real));
                    imaginary = add(imaginary, integer(c.imaginary));
                } else out.push_back(std::move(term));
                continue;
            }
            if (!total(term)) {
                out.push_back(std::move(term));
                continue;
            }
            rational coefficient(1);
            if (term.symtype() == type::multiply) {
                const auto& fs = get<product_node>(term).factors;
                if (auto c = fs.front().exact_value()) {
                    coefficient = *c;
                    auto body = fs.size() == 2 ? fs.back() : pack(list(fs.begin() + 1, fs.end()));
                    term = std::move(body);
                }
            }
            auto& total = groups[std::move(term)];
            total = total + coefficient;
        }
        if (imaginary && constant.denominator() == 1) {
            out.push_back(expr::complex(expr(constant), imaginary));
            constant = rational();
        }
        else if (imaginary) out.push_back(expr::complex(0, imaginary));
        if (approx && constant.denominator() == 1 && cfg.int_float == run_config::int_float_mode::merge_as_float) {
            *approx += double(constant.numerator());
            constant = rational();
        }
        if (approx && *approx != 0) out.emplace_back(*approx);
        if (constant.numerator()) out.push_back(expr(constant));
        bool exposed_sum = false;
        while (!groups.empty()) {
            auto entry = groups.extract(groups.begin());
            if (!entry.mapped().numerator()) continue;
            auto term = scale(entry.mapped(), std::move(entry.key()));
            if (term.symtype() == type::add) {
                // A coefficient just became one, e.g. 2(x+y) - (x+y).
                // Each retry removes at least one nested sum and never expands products.
                exposed_sum = true;
                const auto& items = get<sum_node>(term).terms;
                out.insert(out.end(), items.begin(), items.end());
            } else out.push_back(std::move(term));
        }
        if (exposed_sum) return sum(std::move(out));
        if (out.empty()) return approx ? expr(*approx) : expr(0);
        if (out.size() == 1) return std::move(out.front());
        return expr::make_addition(std::move(out));
    }

    expr quotient(expr a, expr b) const {
        if (zero(b)) throw std::domain_error("symmath: division by zero");
        if (b.symtype() == type::variable) {
            const auto& v = get<var_node>(b);
            if (!v.subscript && ctx.positive_.contains(v.name) && a.structurally_equal(b)) return 1;
        }
        if (auto divisor = b.exact_value()) {
            if (divisor->numerator() == divisor->denominator()) return a;
            if (auto value = a.exact_value()) return expr(*value / *divisor);
            list fs;
            fs.push_back(expr(rational(1) / *divisor));
            if (a.symtype() == type::multiply) {
                const auto& items = get<product_node>(a).factors;
                fs.insert(fs.end(), items.begin(), items.end());
            } else fs.push_back(std::move(a));
            return product(std::move(fs));
        }
        expr result;
        result.m_value = std::make_shared<const divide_node>(divide_node{std::move(a), std::move(b)});
        return result;
    }

    static expr power(expr base, expr exponent) {
        if (is(exponent, 1)) return base;
        if (exponent.symtype() == type::integer) {
            I n = integer(exponent);
            if (auto q = base.exact_value(); q && (q->numerator() || n))
                return expr(q->pow(n));
            if (n > 1 && base.symtype() == type::function) {
                const auto& fn = get<function_node>(base);
                if (fn.name == "sqrt" && !fn.subscript && !fn.superscript &&
                    fn.args[0].symtype() == type::integer && integer(fn.args[0]) > 0) {
                    auto q = rational(integer(fn.args[0])).pow(n / 2);
                    return n % 2 ? scale(q, std::move(base)) : expr(q);
                }
            }
        }
        return expr::power(std::move(base), std::move(exponent));
    }

    static expr unary(std::string name, expr arg) {
        list args;
        args.push_back(std::move(arg));
        return expr::function(std::move(name), std::move(args));
    }

    expr root(expr arg) const {
        if (auto q = arg.exact_value(); q && q->numerator() >= 0) {
            const I a = floor_root(q->numerator()), b = floor_root(q->denominator());
            if (a * a == q->numerator() && b * b == q->denominator()) return expr(rational(a, b));
            // Bound trial division. The unreduced radical remains exact.
            if (q->denominator() == 1) {
                I outside = 1, inside = q->numerator();
                for (I i = 2; i <= 256 && i * i <= inside; ++i) {
                    while (inside % (i * i) == 0) {
                        inside /= i * i;
                        outside *= i;
                    }
                }
                if (outside > 1) return scale(outside, unary("sqrt", inside));
            }
        }
        if (arg.symtype() == type::power) {
            const auto& p = get<power_node>(arg);
            if (is(p.exponent, 2) && p.base.symtype() == type::variable) {
                const auto& v = get<var_node>(p.base);
                if (!v.subscript && ctx.positive_.contains(v.name)) return p.base.copy();
                if (!v.subscript && ctx.real_.contains(v.name)) return unary("abs", p.base.copy());
            }
        }
        return unary("sqrt", std::move(arg));
    }

    // Exact multiples of pi on the 30 and 45 degree grids. Reduce the
    // numerator before scaling so even very large integer periods are safe.
    static std::optional<expr> angle(std::string_view name, const expr& x) {
        rational q(1);
        if (x.symtype() == type::multiply) {
            const auto& factors = get<product_node>(x).factors;
            if (factors.size() != 2 || !factors.back().structurally_equal(constants::pi)) return {};
            auto factor = factors.front().exact_value();
            if (!factor) return {};
            q = *factor;
        } else if (!x.structurally_equal(constants::pi)) return {};
        const I d = q.denominator();
        if (12 % d) return {};
        I unit = (q.numerator() % (2 * d)) * (12 / d);
        if (name == "cos") unit += 6;
        unit = (unit + 24) % 24;
        const bool negative = unit >= 12;
        unit %= 12;
        if (unit > 6) unit = 12 - unit;
        const I sign = negative ? -1 : 1;
        if (unit == 0) return expr(0);
        if (unit == 2) return expr(rational(sign, 2));
        if (unit == 3 || unit == 4)
            return scale(rational(sign, 2), unary("sqrt", unit == 3 ? 2 : 3));
        if (unit == 6) return expr(sign);
        return {};
    }

    expr function(const expr& e, int depth) const {
        const auto& f = get<function_node>(e);
        // Keep binders opaque until local symbol scopes are available.
        ctx.lookup(f.name, f.args.size());
        if (auto sig = find_function_signature(f.name); sig && sig->binds_variable)
            return e.copy();
        list args;
        args.reserve(f.args.size());
        bool unchanged = !f.subscript && !f.superscript;
        for (const auto& arg : f.args) {
            args.push_back(visit(arg, depth + 1));
            unchanged = unchanged && arg.structurally_equal(args.back());
        }
        if (!f.subscript && !f.superscript && args.size() == 1) {
            if (f.name == "sin" || f.name == "cos")
                if (auto value = angle(f.name, args.front())) return *value;
            if ((f.name == "ln" || f.name == "log") && args.front().structurally_equal(constants::e))
                return 1;
            if (f.name == "abs") {
                if (auto q = args.front().exact_value()) return *q < 0 ? -*q : *q;
            }
            if (f.name == "arctan") {
                if (is(args.front(), 0)) return 0;
                if (is(args.front(), 1) || is(args.front(), -1))
                    return expr(rational(integer(args.front()), 4)) * constants::pi;
            }
            if (f.name == "exp" && is(args.front(), 1)) return constants::e;
            if (f.name == "sqrt") return root(std::move(args.front()));
            if (is(args.front(), 0)) {
                if (f.name == "sin" || f.name == "sinh" || f.name == "tan" || f.name == "abs") return 0;
                if (f.name == "cos" || f.name == "cosh" || f.name == "exp") return 1;
            }
            if (f.name == "ln" && is(args.front(), 1)) return 0;
        }
        if (unchanged) return e;
        std::optional<expr> sub, sup;
        if (f.subscript) sub = visit(*f.subscript, depth + 1);
        if (f.superscript) sup = visit(*f.superscript, depth + 1);
        return expr::function(f.name, std::move(args), std::move(sub), std::move(sup));
    }

public:
    explicit simplifier(const context& c) : ctx(c), cfg(c.config) {}

    expr visit(const expr& e, int depth = 0) const {
        if (depth > cfg.max_depth) throw std::runtime_error("symmath: max depth exceeded");
        if (!depth || e.symtype() == type::variable || !e.shared_node()) return reduce(e, depth);
        if (!cache) cache.emplace();
        const auto* key = e.node_address();
        auto it = cache->find(key);
        if (it != cache->end() && it->second.depth == depth) return it->second.value;
        auto result = reduce(e, depth);
        cache->insert_or_assign(key, cached_result{depth, result});
        return result;
    }

private:
    expr reduce(const expr& e, int depth) const {
        switch (e.symtype()) {
        case type::add: {
            const auto& terms = get<sum_node>(e).terms;
            if (depth < cfg.max_depth && std::ranges::all_of(terms, [](const expr& term) {
                    return term.symtype() == type::integer;
                })) {
                I value = 0;
                for (const auto& term : terms) value = add(value, integer(term));
                return value;
            }
            return sum(children(terms, type::add, depth));
        }
        case type::multiply: {
            const auto& fs = get<product_node>(e).factors;
            if (depth < cfg.max_depth && std::ranges::all_of(fs, [](const expr& item) {
                    return item.symtype() == type::integer || item.symtype() == type::fraction;
                })) {
                rational value(1);
                for (const auto& factor : fs) value = value * *factor.exact_value();
                return value;
            }
            if (depth < cfg.max_depth && fs.size() == 2 && fs.back().symtype() == type::variable) {
                if (auto q = fs.front().exact_value()) {
                    if (!q->numerator()) return 0;
                    if (*q == 1) return fs.back();
                    return e; // Already a canonical scalar multiple.
                }
            }
            return product(children(fs, type::multiply, depth));
        }
        case type::divide: {
            const auto& d = get<divide_node>(e);
            return quotient(visit(d.numerator, depth + 1), visit(d.denominator, depth + 1));
        }
        case type::power: {
            const auto& p = get<power_node>(e);
            return power(visit(p.base, depth + 1), visit(p.exponent, depth + 1));
        }
        case type::integral: {
            const auto& f = get<integral_node>(e);
            auto local = ctx;
            local.config.max_depth -= depth + 1;
            if (f.lower) return local.integrate(f.body, f.variable, *f.lower, *f.upper);
            return local.integrate(f.body, f.variable);
        }
        case type::function: return function(e, depth);
        case type::complex: {
            const auto& c = get<complex_node>(e);
            auto real = visit(c.real, depth + 1);
            auto imag = visit(c.imaginary, depth + 1);
            if (zero(imag)) return real;
            return expr::complex(std::move(real), std::move(imag));
        }
        default: return e.copy();
        }
    }
};

symobject context::simplify(const symobject& e) const {
    if (has_bodies_) return simplifier(*this).visit(expand_calls(e));
    return simplifier(*this).visit(e);
}
symobject symobject::run() const {
    // Immutable defaults only. Each simplify() still creates an isolated pass.
    static const context defaults;
    return defaults.simplify(*this);
}
symobject symobject::run(const run_config& cfg) const {
    context c;
    c.config = cfg;
    return c.simplify(*this);
}

} // namespace scl2::sym
