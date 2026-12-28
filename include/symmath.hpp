/*
    Symbolic math (symmath)

    namespace: scl2::sym
    C++23 scalar expression prototype. Include tensor.hpp separately for matrix<symobject>.
*/

#pragma once
#include <cstdint>
#include <vector>
#include <set>
#include <string>
#include <string_view>
#include <algorithm>
#include <stdexcept>
#include <variant>
#include <limits>
#include <concepts>
#include <type_traits>
#include <cmath>
#include <optional>

#include "rational.hpp"
#include <memory>
#include <functional>
#include <map>
#include <span>
#include <utility>

namespace scl2 {
class latex_printer;   // LaTeX 输出模块（latex.hpp）的渲染器，经 friend 读取节点数据
class latex_parser;    // LaTeX 输入解析器（latex.hpp），经 friend 读取节点数据
}

namespace scl2::sym {

// type of symbolic object
enum class type {
    none,
    integer, floatpoint, fraction, complex,
    matrix, vector, special,
    add, multiply, divide,
    power,
    constant, variable, function, derivative, integral,    // 变量与符号函数（sin/cos…），保留为树节点
};

enum class constant_id { pi, e };

// Construction preserves the expression, not the original spelling.
// Only run() / context::simplify() collect scalar factors and like terms.
// Arithmetic is checked int64. Unrepresentable intermediates throw overflow_error.
struct run_config {
    // 整数与浮点异类共存时的合并策略
    enum class int_float_mode : uint8_t {
        keep_separate = 0,  // 不合并（默认）：int64 不被 double 吃掉精度
        merge_as_float = 1, // 整数并入浮点（近似；大整数 > 2^53 会丢精度）
    };
    int_float_mode int_float = int_float_mode::keep_separate;
    bool fold_integer_complex = true;   // 折叠纯整数复数（整数档精确，安全）
    int  max_depth = 4096;              // 化简递归深度上限（防爆栈）
    // Expansion and collection budgets. Integration by parts also shares max_terms across summands.
    size_t max_terms = 16384;
    size_t max_products = 262144;
};

// —— 标准函数签名表 ——
// 记录标准符号函数（sin、cos、log…）的元数（实参个数）约束，供构造时校验，
// 以防 LaTeX 等外部输入凭空造出 sin(x, y) 这类无效表达式。
// 未登记的名字一律视为用户自定义函数，元数不限。
// max_args == -1 表示参数个数无上限。
class symobject;
using unary_derivative = symobject (*)(const symobject&);

struct function_signature {
    const char* name;
    int min_args;
    int max_args;
    unary_derivative derivative = nullptr; // d f(u) / du, before the chain rule
    bool binds_variable = false;
};

// 查询标准函数签名；未登记的自定义函数返回 nullptr。
const function_signature* find_function_signature(std::string_view name);

// —— 语义节点（表示层与语义层一一对应）——
// 每个 variant 备选恰好对应一种语义节点，因此不再需要旁路的 m_type 来区分
// “同一表示、多种含义”。sum / product 是 n 元节点（保存操作数列表），因此
// a+b+c 能自动拼成同一个列表；同时嵌套 add 子项仍可存在，显式分组
// (a+b)+c 也能被表示。
struct derivative_node;
struct integral_node;
struct complex_node;
struct power_node;
struct sum_node;
struct product_node;
struct divide_node;
struct var_node;
struct function_node;

class symobject {
public:

    type symtype() const;   // 由当前 variant 备选推导，不再存储

    bool is_scalar() const;

    bool is_operation() const;
    bool is_array_operation() const; // like add, multiply, where sequence doesn't matter

    // Simplify the symobject tree to make a result that is as simple as possible.
    // This is the core of the symbolic math system. However, it is quite possible
    // that for a long period of time, this function will be incomplete and not work for all cases.
    symobject run() const;
    // Scalar derivative on the common differentiability domain. Other symbols are independent.
    // The result is simplified. Unknown functions retain formal partial derivatives.
    symobject diff(const symobject& variable) const;
    // One primitive without an arbitrary additive constant, or a formal integral.
    // Integration by parts handles P(x) times exp, sin, cos, sinh or cosh of ax+b
    // for nonzero rational a. Excess terms or coefficient overflow keep the integral formal.
    // For real simple poles, assume_real enables ln|x-r|. Definite rational integrals
    // require the original exclusions to be verified on the closed interval.
    symobject integrate(const symobject& variable) const;
    symobject integrate(const symobject& variable, const symobject& lower, const symobject& upper) const;
    // Pure construction, including for LaTeX input. Bounds must be supplied as a pair.
    static symobject integral(symobject body, symobject variable,
                              std::optional<symobject> lower = {}, std::optional<symobject> upper = {});
    // Polynomial through degree in (variable-center). Requires rational64 coefficients.
    symobject taylor(const symobject& variable, size_t degree, num::rational64 center = 0) const;
    // Expand scalar sums/products and positive integer powers. Functions stay opaque.
    symobject expand() const;
    // Collect in descending powers. Throws domain_error for a non-polynomial in variable.
    symobject collect(const symobject& variable) const;
    // Simultaneous substitution. Inserted values are not revisited or simplified.
    using bindings = std::vector<std::pair<symobject, symobject>>;
    symobject substitute(const symobject& variable, const symobject& value) const;
    symobject substitute(const bindings& values) const;
    explicit symobject(constant_id c) : m_value(c) {}
    static symobject partial(symobject call, std::vector<size_t> indices);
    // 同 run()，但以给定策略配置驱动（默认配置下与 run() 等价）。
    symobject run(const run_config& cfg) const;

    bool structurally_equal(const symobject& other) const {
        return compare(*this, other) == 0;
    }

    symobject() = default;
    symobject(const symobject&) noexcept = default;
    symobject& operator=(const symobject&) noexcept = default;
    symobject(symobject&& other) noexcept;
    symobject& operator=(symobject&& other) noexcept;

    symobject(num::rational64 q) {
        if (q.is_integer()) m_value = q.numerator();
        else m_value = q;
    }

    // Empty for symbolic and approximate expressions. No implicit evaluation.
    std::optional<num::rational64> exact_value() const noexcept;
    // Inline numeric values have no node identity.
    bool same_node(const symobject& other) const noexcept;

    template<typename T>
    requires std::is_integral_v<T>
    symobject(T value) {
        if constexpr (std::is_unsigned_v<T>)
            if (value > static_cast<uint64_t>(INT64_MAX))
                throw std::overflow_error("symmath: integer out of range");
        m_value = static_cast<int64_t>(value);
    }

    template<typename T>
    requires std::is_floating_point_v<T>
    symobject(T value) { m_value = static_cast<double>(value); }

    symobject operator+(const symobject& other) const;
    symobject operator-(const symobject& other) const;
    symobject operator-() const;   // 一元取负：原子变号；复合 -> (-1)*expr
    symobject operator*(const symobject& other) const;
    symobject operator/(const symobject& other) const;

    // Compatibility shorthand for a value copy. Published subtrees are immutable.
    symobject copy() const noexcept { return *this; }

    // 插入符号变量 / 符号函数（sin、cos 等）。它们作为树节点存在
    // （type::variable / type::function），不会在此处展开；
    // run() 与后续代数规则可识别并利用。
    // subscript 用于 a_1、x_i 这类带下标符号；无下标则留空。
    static symobject variable(std::string name,
                              std::optional<symobject> subscript = std::nullopt);
    // subscript / superscript 承载 \sum_{i=1}^{n}、\lim_{x \to 0} 这类 LaTeX 上下标结构，
    // 普通函数（\sin 等）留空。
    static symobject function(std::string name, std::vector<symobject> args,
                              std::optional<symobject> subscript = std::nullopt,
                              std::optional<symobject> superscript = std::nullopt);

    // 构造幂节点 base^exponent（纯结构，不化简）。
    static symobject power(symobject base, symobject exponent);

    // 构建复数 real + imag·i。实 / 虚均可为任意表达式（如 complex(0, 4x+5)
    // 表示 i·(4x+5)），因此复数节点可承载一般符号表达式。
    static symobject complex(symobject real, symobject imag);

    symobject& append_component(symobject object);

protected:
    static symobject make_addition(std::vector<symobject>&& operands);

private:
    friend class ::scl2::latex_printer;   // LaTeX 输出模块需读取节点私有内容
    friend class ::scl2::latex_parser;    // LaTeX 输入解析需读取节点私有内容
    friend class simplifier;
    friend class differentiator;
    friend class integrator;
    friend class taylor_builder;
    friend class rewriter;
    friend class algebra;
    bool contains_variable(const symobject& variable, int budget) const;
    // 结构全序（供 run() 内 canonical 排序 / 同类项 key 使用；只读，不改树）
    static int compare(const symobject& a, const symobject& b);

    const void* node_address() const noexcept;
    bool shared_node() const noexcept;
    std::variant<
        std::monostate,                   // none
        int64_t, double,                  // integer / floatpoint
        num::rational64,                  // fraction
        std::shared_ptr<const complex_node>,    // complex
        std::shared_ptr<const power_node>,      // power
        std::shared_ptr<const sum_node>,        // add（n 元，操作数列表）
        std::shared_ptr<const product_node>,    // multiply（n 元，因子列表）
        std::shared_ptr<const divide_node>,     // divide（二元，显式分层）
        std::shared_ptr<const std::vector<symobject>>, // vector
        std::shared_ptr<const var_node>,        // variable（符号变量）
        std::shared_ptr<const function_node>,   // function（sin/cos…，保留不展开）
        std::shared_ptr<const derivative_node>,
        constant_id,
        std::shared_ptr<const integral_node>
    > m_value;
};

// —— 语义节点完整定义（此处 symobject 已完整）——
namespace constants {
inline const symobject pi{constant_id::pi};
inline const symobject e{constant_id::e};
}

struct integral_node {
    symobject body, variable;
    std::optional<symobject> lower, upper;
};

struct complex_node  { symobject real, imaginary; };
struct power_node    { symobject base, exponent; };
struct sum_node      { std::vector<symobject> terms; };     // n 元加法
struct product_node  { std::vector<symobject> factors; };   // n 元乘法
struct divide_node   { symobject numerator, denominator; };
// 符号变量 x、y…；可带下标（a_1、x_i）
struct var_node      { std::string name; std::optional<symobject> subscript; };
// 符号函数 sin/cos… 也可以承载大算子（\sum、\int、\lim）的上下限结构。
// 大算子的 body 作为 args[0]；上下限为空时即普通函数。
struct function_node {
    std::string name;
    std::vector<symobject> args;
    std::optional<symobject> subscript;    // \sum_{下标} / \lim_{x \to 0}
    std::optional<symobject> superscript;  // \sum^{上标}
};

// A formal derivative either differentiates an expression by a symbol or
// differentiates a function by a sequence of zero-based argument positions.
struct derivative_node {
    symobject operand;
    std::variant<symobject, std::vector<size_t>> respect_to;
};

using partial_rule = std::function<symobject(std::span<const symobject>, size_t)>;

// Sparse powers. The zero polynomial has no entries and no degree.
using polynomial_coefficients = std::map<int64_t, symobject, std::greater<>>;
struct polynomial_division {
    symobject quotient;
    symobject remainder;
};

// Q(x) with the domain of the input. Every entry in nonzero must be nonzero,
// even if its factor has disappeared from denominator during cancellation.
struct rational_form {
    symobject variable, numerator, denominator;
    std::vector<symobject> nonzero;

    symobject expression() const; // bare quotient, without the side conditions
    num::rational64 at(num::rational64 point) const; // checks the original domain
};

struct pole_term {
    num::rational64 coefficient, root;
    int64_t order; // coefficient / (x - root)^order
};

struct partial_fractions {
    symobject polynomial;
    std::vector<pole_term> poles;
    rational_form remainder; // includes all original exclusions, even for zero remainder
    symobject expression() const; // bare sum without side conditions
    num::rational64 at(num::rational64 point) const;
};

enum class solution_kind { finite, all_in_domain, unresolved };
struct real_solutions {
    solution_kind kind = solution_kind::finite;
    std::vector<symobject> roots; // distinct known roots; finite + empty means no solution
    std::vector<symobject> nonzero;
    bool positive_only = false;
    symobject residual; // unresolved factor, if any
};

// Assumptions apply to free, unsubscripted scalar names in this context.
// No global state. Each call starts a new simplification pass.
class context {
public:
    run_config config;
    void assume_real(std::string name) { real_.insert(std::move(name)); }
    void assume_positive(std::string name) { positive_.insert(std::move(name)); }
    symobject simplify(const symobject& expr) const;
    symobject differentiate(const symobject& expr, const symobject& variable) const;

    symobject integrate(const symobject& expr, const symobject& variable) const;
    symobject integrate(const symobject& expr, const symobject& variable,
                        const symobject& lower, const symobject& upper) const;

    // Coefficients in ascending powers of (variable-center), including zeros.
    // Unsupported expressions or singular centers throw domain_error. The degree
    // is inclusive, max_terms bounds degree+1 and max_products bounds series work.
    std::vector<num::rational64> taylor_coefficients(const symobject& expr, const symobject& variable,
                                                     size_t degree, num::rational64 center = 0) const;
    symobject taylor(const symobject& expr, const symobject& variable,
                     size_t degree, num::rational64 center = 0) const;

    symobject expand(const symobject& expr) const;
    symobject collect(const symobject& expr, const symobject& variable) const;
    polynomial_coefficients coefficients(const symobject& expr, const symobject& variable) const;
    // Euclidean division in Q[variable]. No cancellation of symbolic denominators.
    polynomial_division divmod(const symobject& dividend, const symobject& divisor,
                               const symobject& variable) const;

    // Monic gcd in Q[variable], with gcd(0,0) = 0.
    symobject polynomial_gcd(const symobject& a, const symobject& b, const symobject& variable) const;

    // Univariate exact arithmetic. Pass the original expression to preserve exclusions.
    rational_form together(const symobject& expr, const symobject& variable) const;
    rational_form cancel(const symobject& expr, const symobject& variable) const;
    // Split rational linear poles, retaining any unsplit proper fraction.
    partial_fractions apart(const symobject& expr, const symobject& variable) const;
    // Extract rational linear factors and retain the remaining polynomial.
    symobject factor(const symobject& expr, const symobject& variable) const;
    // Accepts lhs = rhs or a single expression interpreted as expr = 0.
    real_solutions solve_real(const symobject& equation, const symobject& variable) const;

    // Formula definitions are expanded before simplification and differentiation.
    void define_function(std::string name, std::vector<symobject> parameters, symobject body);
    symobject evaluate(const symobject& expr, const symobject::bindings& values) const;
    // The callback supplies a partial derivative. The engine applies the chain rule.
    void register_function(std::string name, size_t arity, partial_rule rule);
    symobject function(std::string name, std::vector<symobject> args) const;

private:
    friend class algebra;
    friend class simplifier;
    friend class differentiator;
    friend class integrator;
    friend class rewriter;
    struct definition {
        size_t arity;
        partial_rule partial;
        std::vector<symobject> parameters{};
        std::optional<symobject> body{};
    };
    bool has_bodies_ = false;
    symobject expand_calls(const symobject& expr) const;
    std::map<std::string, definition, std::less<>> definitions_;
    const definition* lookup(std::string_view name, size_t arity) const;
    std::set<std::string> real_, positive_;
};

} // namespace scl2::sym
