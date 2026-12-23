#include "symmath.hpp"

#include <memory>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace scl2::sym {

// variant 备选索引 与 语义 type 的对应：
//   0 none, 1 integer, 2 floatpoint, 3 fraction, 4 complex,
//   5 power, 6 add(sum), 7 multiply(product), 8 divide, 9 vector,
//   10 variable, 11 function, 12 derivative, 13 constant, 14 integral
type symobject::symtype() const
{
    switch (m_value.index()) {
        case 0:  return type::none;
        case 1:  return type::integer;
        case 2:  return type::floatpoint;
        case 3:  return type::fraction;
        case 4:  return type::complex;
        case 5:  return type::power;
        case 6:  return type::add;
        case 7:  return type::multiply;
        case 8:  return type::divide;
        case 9:  return type::vector;
        case 10: return type::variable;
        case 11: return type::function;
        case 12: return type::derivative;
        case 13: return type::constant;
        case 14: return type::integral;
        default: return type::none;
    }
}

bool symobject::is_scalar() const
{
    const type t = symtype();
    return t == type::constant || t == type::integer || t == type::floatpoint
        || t == type::fraction || t == type::complex;
}

bool symobject::is_operation() const
{
    const type t = symtype();
    return t == type::add || t == type::multiply
        || t == type::divide || t == type::power || t == type::derivative || t == type::integral;
}

bool symobject::is_array_operation() const
{
    const type t = symtype();
    return t == type::add || t == type::multiply;
}

symobject symobject::operator+(const symobject& other) const
{
    // invalid state spreading
    if (symtype() == type::none || other.symtype() == type::none)
        return symobject();

    // 构造阶段不做化简：无论是否同型、是否可即时合并，都只做 n 元结构拼接
    // （嵌套 add 项自动 flatten）。数值合并等无损化简一律推迟到 run()，
    // 因此 operator+ 恒定是纯结构、可预测的。
    std::vector<symobject> terms;
    auto append_terms_of = [](std::vector<symobject>& v, const symobject& s) {
        if (s.symtype() == type::add)
            for (const auto& t : std::get<std::shared_ptr<const sum_node>>(s.m_value)->terms)
                v.push_back(t.copy());
        else
            v.push_back(s.copy());
    };
    append_terms_of(terms, *this);
    append_terms_of(terms, other);

    if (terms.empty()) return symobject();
    if (terms.size() == 1) return std::move(terms[0]);
    return make_addition(std::move(terms));
}

symobject symobject::operator-() const
{
    // 一元取负：原子直接变号；复合表达式用 (-1) * expr 表示。
    // 这样减法统一归入加法，项可带负系数，无需单独的减法节点。
    if (symtype() == type::integer && std::get<int64_t>(m_value) != INT64_MIN)
        return symobject(-std::get<int64_t>(m_value));
    if (symtype() == type::floatpoint)
        return symobject(-std::get<double>(m_value));

    std::vector<symobject> factors;
    factors.push_back(symobject(-1));
    factors.push_back(copy());
    symobject r;
    r.m_value = std::make_shared<const product_node>(product_node{ std::move(factors) });
    return r;
}

symobject symobject::operator-(const symobject& other) const
{
    if (symtype() == type::none || other.symtype() == type::none)
        return symobject();

    // a - b == a + (-b)：减法并入加法（负项带负系数），数值化简交给 run()。
    return (*this) + (-other);
}

symobject symobject::operator*(const symobject& other) const
{
    if (symtype() == type::none || other.symtype() == type::none)
        return symobject();

    // 构造阶段不做化简：纯 n 元结构拼接（multiply 因子自动 flatten），
    // 数值合并等无损化简推迟到 run()。
    std::vector<symobject> factors;
    auto append_factors_of = [](std::vector<symobject>& v, const symobject& s) {
        if (s.symtype() == type::multiply)
            for (const auto& f : std::get<std::shared_ptr<const product_node>>(s.m_value)->factors)
                v.push_back(f.copy());
        else
            v.push_back(s.copy());
    };
    append_factors_of(factors, *this);
    append_factors_of(factors, other);

    if (factors.empty()) return symobject();
    if (factors.size() == 1) return std::move(factors[0]);

    symobject result;
    result.m_value = std::make_shared<const product_node>(product_node{ std::move(factors) });
    return result;
}

symobject symobject::operator/(const symobject& other) const
{
    if (symtype() == type::none || other.symtype() == type::none)
        return symobject();

    symobject result;
    result.m_value = std::make_shared<const divide_node>(
        divide_node{ this->copy(), other.copy() });
    return result;
}

symobject::symobject(symobject&& other) noexcept
    : m_value(std::exchange(other.m_value, std::monostate{})) {}

symobject& symobject::operator=(symobject&& other) noexcept
{
    if (this != &other) m_value = std::exchange(other.m_value, std::monostate{});
    return *this;
}

std::optional<num::rational64> symobject::exact_value() const noexcept
{
    if (auto n = std::get_if<int64_t>(&m_value)) return num::rational64(*n);
    if (auto q = std::get_if<num::rational64>(&m_value)) return *q;
    return {};
}

const void* symobject::node_address() const noexcept
{
    return std::visit([](const auto& item) -> const void* {
        if constexpr (requires { item.get(); }) return item.get();
        else return nullptr;
    }, m_value);
}

bool symobject::shared_node() const noexcept
{
    return std::visit([](const auto& item) {
        if constexpr (requires { item.use_count(); }) return item.use_count() > 1;
        else return false;
    }, m_value);
}

bool symobject::same_node(const symobject& other) const noexcept
{
    const auto* address = node_address();
    return address && address == other.node_address();
}

symobject& symobject::append_component(symobject object)
{
    // Replace only the root. Existing copies and their descendants stay valid.
    switch (symtype()) {
        case type::add: {
            auto terms = std::get<std::shared_ptr<const sum_node>>(m_value)->terms;
            terms.push_back(std::move(object));
            m_value = std::make_shared<const sum_node>(sum_node{std::move(terms)});
            break;
        }
        case type::multiply: {
            auto factors = std::get<std::shared_ptr<const product_node>>(m_value)->factors;
            factors.push_back(std::move(object));
            m_value = std::make_shared<const product_node>(product_node{std::move(factors)});
            break;
        }
        case type::vector: {
            auto elements = *std::get<std::shared_ptr<const std::vector<symobject>>>(m_value);
            elements.push_back(std::move(object));
            m_value = std::make_shared<const std::vector<symobject>>(std::move(elements));
            break;
        }
        default:
            throw std::runtime_error("symobject::append_component: not an array operation");
    }
    return *this;
}

symobject symobject::variable(std::string name, std::optional<symobject> subscript)
{
    symobject res;
    res.m_value = std::make_shared<const var_node>(
        var_node{ std::move(name), std::move(subscript) });
    return res;
}

// 构造幂节点（纯结构，不化简）。
symobject symobject::power(symobject base, symobject exponent)
{
    symobject res;
    res.m_value = std::make_shared<const power_node>(
        power_node{ std::move(base), std::move(exponent) });
    return res;
}

symobject symobject::function(std::string name, std::vector<symobject> args,
                              std::optional<symobject> subscript,
                              std::optional<symobject> superscript)
{
    // 元数校验：标准函数的实参个数必须落在签名区间内。
    // 校验发生在构造期（同属“不化简”范畴），保证外部输入不会产生无效表达式；
    // 未登记的名字视为自定义函数，不校验。
    if (const function_signature* sig = find_function_signature(name)) {
        const int n = static_cast<int>(args.size());
        if (n < sig->min_args || (sig->max_args >= 0 && n > sig->max_args)) {
            throw std::invalid_argument(
                "symobject::function: bad arity for '" + name + "' ("
                + std::to_string(n) + " args)");
        }
    }

    symobject res;
    res.m_value = std::make_shared<const function_node>(
        function_node{ std::move(name), std::move(args),
                       std::move(subscript), std::move(superscript) });
    return res;
}

symobject symobject::complex(symobject real, symobject imag)
{
    symobject res;
    res.m_value = std::make_shared<const complex_node>(
        complex_node{ std::move(real), std::move(imag) });
    return res;
}

// 表示层工厂：把操作数原样打包成 add 节点（不 flatten）。
// 需要扁平化请走 operator+（它会展开嵌套 add）。
symobject symobject::make_addition(std::vector<symobject>&& operands)
{
    symobject res;
    res.m_value = std::make_shared<const sum_node>(sum_node{ std::move(operands) });
    return res;
}

// 结构全序：先按 type，再同类内容字典序（数字自然序、字符串 lexicographic、
// 列表逐个元素）。仅供 run() 内 canonical 排序 / 同类项 key 使用 —— 只读，不改树，
// 构造与输出不受影响。
int symobject::compare(const symobject& a, const symobject& b)
{
    const type ta = a.symtype(), tb = b.symtype();
    if (ta != tb) return static_cast<int>(ta) < static_cast<int>(tb) ? -1 : 1;

    if (a.same_node(b)) return 0;
    auto cmp_optional = [](const auto& x, const auto& y) {
        if (bool(x) != bool(y)) return x ? 1 : -1;
        return x ? compare(*x, *y) : 0;
    };
    auto cmp_seq = [&](const std::vector<symobject>& x,
                       const std::vector<symobject>& y) -> int {
        if (x.size() != y.size()) return x.size() < y.size() ? -1 : 1;
        for (size_t i = 0; i < x.size(); ++i)
            if (int c = compare(x[i], y[i])) return c;
        return 0;
    };

    switch (ta) {
        case type::none: return 0;
        case type::constant: {
            auto x = std::get<constant_id>(a.m_value), y = std::get<constant_id>(b.m_value);
            return x < y ? -1 : x > y;
        }
        case type::integer: {
            const int64_t x = std::get<int64_t>(a.m_value);
            const int64_t y = std::get<int64_t>(b.m_value);
            return x < y ? -1 : (x > y ? 1 : 0);
        }
        case type::floatpoint: {
            const double x = std::get<double>(a.m_value);
            const double y = std::get<double>(b.m_value);
            if (std::isnan(x) || std::isnan(y))
                return int(std::isnan(x)) - int(std::isnan(y));
            return x < y ? -1 : (x > y ? 1 : 0);
        }
        case type::variable: {
            const auto& x = *std::get<std::shared_ptr<const var_node>>(a.m_value);
            const auto& y = *std::get<std::shared_ptr<const var_node>>(b.m_value);
            if (x.name != y.name) return x.name < y.name ? -1 : 1;
            return cmp_optional(x.subscript, y.subscript);
        }
        case type::fraction: {
            const auto x = std::get<num::rational64>(a.m_value);
            const auto y = std::get<num::rational64>(b.m_value);
            if (x.numerator() != y.numerator()) return x.numerator() < y.numerator() ? -1 : 1;
            return x.denominator() < y.denominator() ? -1 : x.denominator() > y.denominator();
        }
        case type::complex: {
            auto& x = *std::get<std::shared_ptr<const complex_node>>(a.m_value);
            auto& y = *std::get<std::shared_ptr<const complex_node>>(b.m_value);
            if (int c = compare(x.real, y.real)) return c;
            return compare(x.imaginary, y.imaginary);
        }
        case type::power: {
            auto& x = *std::get<std::shared_ptr<const power_node>>(a.m_value);
            auto& y = *std::get<std::shared_ptr<const power_node>>(b.m_value);
            if (int c = compare(x.base, y.base)) return c;
            return compare(x.exponent, y.exponent);
        }
        case type::divide: {
            auto& x = *std::get<std::shared_ptr<const divide_node>>(a.m_value);
            auto& y = *std::get<std::shared_ptr<const divide_node>>(b.m_value);
            if (int c = compare(x.numerator, y.numerator)) return c;
            return compare(x.denominator, y.denominator);
        }
        case type::integral: {
            const auto& x = *std::get<std::shared_ptr<const integral_node>>(a.m_value);
            const auto& y = *std::get<std::shared_ptr<const integral_node>>(b.m_value);
            if (int c = compare(x.variable, y.variable)) return c;
            if (int c = cmp_optional(x.lower, y.lower)) return c;
            if (int c = cmp_optional(x.upper, y.upper)) return c;
            return compare(x.body, y.body);
        }
        case type::derivative: {
            const auto& x = *std::get<std::shared_ptr<const derivative_node>>(a.m_value);
            const auto& y = *std::get<std::shared_ptr<const derivative_node>>(b.m_value);
            if (int c = compare(x.operand, y.operand)) return c;
            if (x.respect_to.index() != y.respect_to.index())
                return x.respect_to.index() < y.respect_to.index() ? -1 : 1;
            if (auto v = std::get_if<symobject>(&x.respect_to))
                return compare(*v, std::get<symobject>(y.respect_to));
            const auto& i = std::get<std::vector<size_t>>(x.respect_to);
            const auto& j = std::get<std::vector<size_t>>(y.respect_to);
            return i < j ? -1 : i > j;
        }
        case type::function: {
            auto& x = *std::get<std::shared_ptr<const function_node>>(a.m_value);
            auto& y = *std::get<std::shared_ptr<const function_node>>(b.m_value);
            if (x.name != y.name) return x.name < y.name ? -1 : 1;
            if (int c = cmp_optional(x.subscript, y.subscript)) return c;
            if (int c = cmp_optional(x.superscript, y.superscript)) return c;
            return cmp_seq(x.args, y.args);
        }
        case type::add: {
            const auto& x = std::get<std::shared_ptr<const sum_node>>(a.m_value)->terms;
            const auto& y = std::get<std::shared_ptr<const sum_node>>(b.m_value)->terms;
            return cmp_seq(x, y);
        }
        case type::multiply: {
            const auto& x = std::get<std::shared_ptr<const product_node>>(a.m_value)->factors;
            const auto& y = std::get<std::shared_ptr<const product_node>>(b.m_value)->factors;
            return cmp_seq(x, y);
        }
        case type::vector: {
            const auto& x = *std::get<std::shared_ptr<const std::vector<symobject>>>(a.m_value);
            const auto& y = *std::get<std::shared_ptr<const std::vector<symobject>>>(b.m_value);
            return cmp_seq(x, y);
        }
        case type::matrix:
        case type::special:
            return 0;   // 尚无对应备选
    }
    return 0;
}

} // namespace scl2::sym
