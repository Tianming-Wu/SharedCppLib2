/*
    LaTeX Module for SharedCppLib2

    This is just a middle layer for user to better distinguish between
    the LaTeX I/O and the string I/O in math module.

    It provides a LaTeX generator (latex_printer) and a LaTeX parser
    (latex_parser / parse_latex) for scl2::sym::symobject, plus some
    convenience wrappers for common LaTeX symbols.

*/

#pragma once

#include "string.hpp"
#include "symmath.hpp"
#include <cctype>
#include <charconv>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace sym = scl2::sym;   // 全局命名空间别名（latex 渲染用）

namespace scl2 {

template<typename CharT>
class basic_latex_string : public scl2::basic_string<CharT>
{
public:
    basic_latex_string() : scl2::basic_string<CharT>() {}

    explicit basic_latex_string(const CharT* s) : scl2::basic_string<CharT>(s) {}
    explicit basic_latex_string(const scl2::basic_string<CharT>& s) : scl2::basic_string<CharT>(s) {}

    scl2::basic_string<CharT> to_string() const {
        return static_cast<scl2::basic_string<CharT>>(*this);
    }
};

// latex symbols
// this module is purely for **convenience**, so wraps of latex symbols are provided.
// this part should include most common symbols.

namespace latex_symbols {

template<typename CharT>
inline basic_latex_string<CharT> fraction(const basic_latex_string<CharT>& numerator, const basic_latex_string<CharT>& denominator) {
    return basic_latex_string<CharT>(std::basic_string<CharT>(u8"\\frac{") + numerator.to_string() + std::basic_string<CharT>(u8"}{") + denominator.to_string() + std::basic_string<CharT>(u8"}"));
}

template<typename CharT>
inline basic_latex_string<CharT> sqrt(const basic_latex_string<CharT>& radicand) {
    return basic_latex_string<CharT>(std::basic_string<CharT>(u8"\\sqrt{") + radicand.to_string() + std::basic_string<CharT>(u8"}"));
}

template<typename CharT>
inline basic_latex_string<CharT> power(const basic_latex_string<CharT>& base, const basic_latex_string<CharT>& exponent) {
    return basic_latex_string<CharT>(std::basic_string<CharT>(u8"{") + base.to_string() + std::basic_string<CharT>(u8"}^{") + exponent.to_string() + std::basic_string<CharT>(u8"}"));
}

template<typename CharT>
inline basic_latex_string<CharT> subscript(const basic_latex_string<CharT>& base, const basic_latex_string<CharT>& sub) {
    return basic_latex_string<CharT>(std::basic_string<CharT>(u8"{") + base.to_string() + std::basic_string<CharT>(u8"}_{") + sub.to_string() + std::basic_string<CharT>(u8"}"));
}

template<typename CharT>
inline basic_latex_string<CharT> summation(const basic_latex_string<CharT>& index, const basic_latex_string<CharT>& lower, const basic_latex_string<CharT>& upper) {
    return basic_latex_string<CharT>(std::basic_string<CharT>(u8"\\sum_{") + index.to_string() + std::basic_string<CharT>(u8"=") + lower.to_string() + std::basic_string<CharT>(u8"}^{") + upper.to_string() + std::basic_string<CharT>(u8"}"));
}

template<typename CharT>
inline basic_latex_string<CharT> integral(const basic_latex_string<CharT>& integrand, const basic_latex_string<CharT>& variable, const basic_latex_string<CharT>& lower, const basic_latex_string<CharT>& upper) {
    return basic_latex_string<CharT>(std::basic_string<CharT>(u8"\\int_{") + lower.to_string() + std::basic_string<CharT>(u8"}^{") + upper.to_string() + std::basic_string<CharT>(u8"} ") + integrand.to_string() + std::basic_string<CharT>(u8" \\, d") + variable.to_string());
}

template<typename CharT>
inline basic_latex_string<CharT> derivative(const basic_latex_string<CharT>& function, const basic_latex_string<CharT>& variable) {
    return basic_latex_string<CharT>(std::basic_string<CharT>(u8"\\frac{d}{d") + variable.to_string() + std::basic_string<CharT>(u8"} ") + function.to_string());
}



} // namespace latex_symbols

using latex_string = basic_latex_string<char>;
using wlatex_string = basic_latex_string<wchar_t>;

// ── symobject → LaTeX 输出 ────────────────────────────────────────────
// 纯文本生成（\frac{..}{..}、^{..}、\sin(..) 等），不负责渲染。
// 不化简、不排序：严格反映当前表达式树（构造原样即输出原样）。
class latex_printer {
public:
    static std::string render(const scl2::sym::symobject& e) { return full(e); }

private:
    using symobject = sym::symobject;

    static std::string f_int(int64_t v) {
        char b[32];
        auto r = std::to_chars(b, b + sizeof b, v);
        return std::string(b, r.ptr);
    }
    static std::string f_flt(double v) {
        char b[64];
        auto r = std::to_chars(b, b + sizeof b, v);
        return std::string(b, r.ptr);
    }

    // 完整体（自身符号内联）
    static std::string full(const symobject& e)
    {
        switch (e.symtype()) {
            case sym::type::none:      return "";
            case sym::type::constant:
                return std::get<sym::constant_id>(e.m_value) == sym::constant_id::pi
                    ? "\\pi" : "\\mathrm{e}";
            case sym::type::integer:   return f_int(std::get<int64_t>(e.m_value));
            case sym::type::floatpoint:return f_flt(std::get<double>(e.m_value));
            case sym::type::variable: {
                auto& v = *std::get<std::shared_ptr<const sym::var_node>>(e.m_value);
                if (v.subscript) return v.name + "_{" + full(*v.subscript) + "}";
                return v.name;
            }
            case sym::type::fraction: {
                const auto f = std::get<num::rational64>(e.m_value);
                return "\\frac{" + f_int(f.numerator()) + "}{" + f_int(f.denominator()) + "}";
            }
            case sym::type::divide: {
                auto& d = *std::get<std::shared_ptr<const sym::divide_node>>(e.m_value);
                return "\\frac{" + full(d.numerator) + "}{" + full(d.denominator) + "}";
            }
            case sym::type::power: {
                auto& p = *std::get<std::shared_ptr<const sym::power_node>>(e.m_value);
                auto base = full(p.base);
                if (base.starts_with('-') || p.base.symtype() == sym::type::add ||
                    p.base.symtype() == sym::type::multiply || p.base.symtype() == sym::type::complex ||
                    p.base.symtype() == sym::type::power)
                    base = "(" + base + ")";
                return "{" + base + "}^{" + full(p.exponent) + "}";
            }
            case sym::type::add: {
                const auto& terms = std::get<std::shared_ptr<const sym::sum_node>>(e.m_value)->terms;
                std::string s;
                bool first = true;
                for (const auto& t : terms) {
                    bool neg = false;
                    std::string body = term(t, neg);
                    if (first) { s = (neg ? "-" : "") + body; first = false; }
                    else       { s += (neg ? " - " : " + ") + body; }
                }
                return s;
            }
            case sym::type::multiply: {
                bool neg = false;
                std::string body = mul_body(e, neg);
                return neg ? "-" + body : body;
            }
            case sym::type::complex: {
                auto& c = *std::get<std::shared_ptr<const sym::complex_node>>(e.m_value);
                const bool rz =
                    (c.real.symtype() == sym::type::integer && std::get<int64_t>(c.real.m_value) == 0)
                    || (c.real.symtype() == sym::type::floatpoint && std::get<double>(c.real.m_value) == 0.0);
                const bool iz =
                    (c.imaginary.symtype() == sym::type::integer && std::get<int64_t>(c.imaginary.m_value) == 0)
                    || (c.imaginary.symtype() == sym::type::floatpoint && std::get<double>(c.imaginary.m_value) == 0.0);

                std::string real_str;
                if (!rz) {
                    const sym::type rt = c.real.symtype();
                    real_str = (rt == sym::type::add || rt == sym::type::complex)
                                   ? "(" + full(c.real) + ")" : full(c.real);
                }
                if (iz) return rz ? "0" : real_str;

                std::string im;
                bool im_neg = false;
                if (c.imaginary.symtype() == sym::type::integer) {
                    const int64_t v = std::get<int64_t>(c.imaginary.m_value);
                    if (v == 1)       im = "i";
                    else if (v == -1) { im = "i"; im_neg = true; }
                    else if (v > 1)   im = f_int(v) + "i";
                    else              { im = f_int(v).substr(1) + "i"; im_neg = true; }
                } else if (c.imaginary.symtype() == sym::type::floatpoint) {
                    const double v = std::get<double>(c.imaginary.m_value);
                    if (v > 0) im = f_flt(v) + "i";
                    else       { im = f_flt(-v) + "i"; im_neg = true; }
                } else {
                    im = "(" + full(c.imaginary) + ")i";   // 表达式虚部：不判整体符号
                }
                if (real_str.empty()) return (im_neg ? "-" : "") + im;
                return real_str + (im_neg ? " - " : " + ") + im;
            }
            case sym::type::integral: {
                const auto& f = *std::get<std::shared_ptr<const sym::integral_node>>(e.m_value);
                std::string text = "\\int";
                if (f.lower) text += "_{" + full(*f.lower) + "}^{" + full(*f.upper) + "}";
                return text + "{" + full(f.body) + "}\\,\\mathrm{d}" + full(f.variable);
            }
            case sym::type::derivative: {
                const auto& d = *std::get<std::shared_ptr<const sym::derivative_node>>(e.m_value);
                if (auto v = std::get_if<symobject>(&d.respect_to))
                    return "\\frac{d}{d" + full(*v) + "}(" + full(d.operand) + ")";
                const auto& indices = std::get<std::vector<size_t>>(d.respect_to);
                const auto& f = *std::get<std::shared_ptr<const sym::function_node>>(d.operand.m_value);
                auto call = full(d.operand);
                if (f.args.size() == 1 && !sym::find_function_signature(f.name)) {
                    call.insert(call.find('('), indices.size(), '\'');
                    return call;
                }
                std::string prefix;
                // The rightmost partial acts first.
                for (auto it = indices.rbegin(); it != indices.rend(); ++it)
                    prefix += "\\partial_{" + std::to_string(*it + 1) + "}";
                return prefix + call;
            }
            case sym::type::function: {
                auto& fn = *std::get<std::shared_ptr<const sym::function_node>>(e.m_value);

                // 中缀关系（\to、=）：a \to b、a = b
                if (fn.name == "to" && fn.args.size() == 2)
                    return full(fn.args[0]) + " \\to " + full(fn.args[1]);
                if (fn.name == "eq" && fn.args.size() == 2)
                    return full(fn.args[0]) + " = " + full(fn.args[1]);

                // 大算子：\sum_{}^{} body / \lim_{} body
                // （上下限本就是这些算子的语义）
                if ((fn.subscript || fn.superscript) && is_big_op(fn.name)) {
                    std::string s = big_op_macro(fn.name);
                    if (fn.subscript)   s += "_{" + full(*fn.subscript) + "}";
                    if (fn.superscript) s += "^{" + full(*fn.superscript) + "}";
                    for (size_t i = 0; i < fn.args.size(); ++i) {
                        if (i) s += ", ";
                        const sym::type bt = fn.args[i].symtype();
                        const bool need_paren = bt == sym::type::add || bt == sym::type::divide
                                             || bt == sym::type::complex;
                        s += need_paren ? " (" + full(fn.args[i]) + ")"
                                        : " " + full(fn.args[i]);
                    }
                    return s;
                }

                // LaTeX 里外形特殊的函数（不是 \name(args) 形式）
                if (fn.name == "sqrt" && fn.args.size() == 1)
                    return "\\sqrt{" + full(fn.args[0]) + "}";
                if (fn.name == "abs" && fn.args.size() == 1)
                    return "\\left|" + full(fn.args[0]) + "\\right|";

                // log：\log(x)、\log_{b}(x)
                // （下标优先；否则取 log(value, base) 的 base）
                if (fn.name == "log" && !fn.args.empty()) {
                    std::string base;
                    if (fn.subscript)             base = full(*fn.subscript);
                    else if (fn.args.size() == 2) base = full(fn.args[1]);
                    const std::string body = "(" + full(fn.args[0]) + ")";
                    return base.empty() ? "\\log" + body : "\\log_{" + base + "}" + body;
                }

                std::string arg;
                for (size_t i = 0; i < fn.args.size(); ++i) {
                    if (i) arg += ", ";
                    arg += full(fn.args[i]);
                }
                // 标准函数（登记在签名表中）直接用 LaTeX 命令名；
                // 自定义函数退化为 \operatorname{name}。
                if (sym::find_function_signature(fn.name))
                    return "\\" + fn.name + "(" + arg + ")";
                return "\\operatorname{" + fn.name + "}(" + arg + ")";
            }
            case sym::type::vector: {
                const auto& v = *std::get<std::shared_ptr<const std::vector<symobject>>>(e.m_value);
                std::string s;
                for (size_t i = 0; i < v.size(); ++i) {
                    if (i) s += ", ";
                    s += full(v[i]);
                }
                return "(" + s + ")";
            }
            case sym::type::matrix:
            case sym::type::special:
                return "";
        }
        return "";
    }

    // 大算子（上下限语义的特殊函数）
    static bool is_big_op(const std::string& name)
    {
        return name == "sum" || name == "prod" || name == "int" || name == "lim";
    }

    // 大算子名字 → LaTeX 命令（\sum、\int…）
    static std::string big_op_macro(const std::string& name)
    {
        if (name == "sum")  return "\\sum";
        if (name == "prod") return "\\prod";
        if (name == "int")  return "\\int";
        if (name == "lim")  return "\\lim";
        return "\\operatorname{" + name + "}";
    }

    // 加法项：把“整体负”剥离为 neg，返回无前导负号体
    static std::string term(const symobject& e, bool& neg)
    {
        neg = false;
        switch (e.symtype()) {
            case sym::type::integer: {
                const int64_t v = std::get<int64_t>(e.m_value);
                if (v < 0) { neg = true; return f_int(v).substr(1); }
                return f_int(v);
            }
            case sym::type::floatpoint: {
                const double v = std::get<double>(e.m_value);
                if (v < 0.0) { neg = true; return f_flt(-v); }
                return f_flt(v);
            }
            case sym::type::multiply:
                return mul_body(e, neg);
            default:
                return full(e);   // fraction/complex 等：符号保留在其内部
        }
    }

    // Printing never evaluates a product, even when both factors are numeric.
    static std::string mul_body(const symobject& e, bool& neg)
    {
        const auto& factors = std::get<std::shared_ptr<const sym::product_node>>(e.m_value)->factors;
        neg = false;
        std::string result;
        for (const auto& f : factors) {
            auto body = full(f);
            const auto t = f.symtype();
            const bool number = t == sym::type::integer || t == sym::type::floatpoint;
            if (number && body.starts_with('-')) {
                neg = !neg;
                body.erase(0, 1);
                if (body == "1" && factors.size() > 1) continue;
            }
            if (number && !result.empty()) result += "\\cdot ";
            if (t == sym::type::add || t == sym::type::complex || t == sym::type::multiply)
                body = "(" + body + ")";
            if (result.ends_with("\\pi") && !body.empty() &&
                std::isalpha(static_cast<unsigned char>(body.front()))) result += " ";
            result += body;
        }
        return result.empty() ? "1" : result;
    }

};

/// @brief symobject → LaTeX 字符串（纯文本，不渲染）。
inline latex_string to_latex(const scl2::sym::symobject& e)
{
    return latex_string(latex_printer::render(e).c_str());
}

// ── LaTeX → symobject 解析 ────────────────────────────────────────────
// 支持的输入子集（与 latex_printer 的输出尽量互为逆，便于往返验证）：
//   数字（整数 / 小数）
//   单字母变量（a_1、x_i 可带下标）
//   + - * / 与 \cdot \times，支持隐式乘法（2x、(a+b)(c+d)）
//   ^ 幂、\frac{}{}、\sqrt{}（含 \sqrt[n]{}）、\left|..\right|、|..|
//   \sin(x) / \sin x、\log_{2}(x)、\operatorname{f}(a, b)
//   \sum_{i=1}^{n} body、\prod、\int、\lim_{x \to 0} body
//   关系：= 与 \to（作为中缀节点保存，不参与运算）
// 约定：字母序列按“单字母变量”切分（xy 即 x·y）；多字母符号请写 \operatorname{name}。
// 说明：解析只构造表达式树，不做任何化简 —— 化简仍只发生在 run()。
class latex_parser {
public:
    static sym::symobject parse(std::string_view text)
    {
        latex_parser p(text);
        sym::symobject e = p.parse_expr();
        p.skip_ws();
        if (!p.eof())
            throw std::invalid_argument(
                "latex_parser: unexpected trailing input at offset "
                + std::to_string(p.m_pos));
        return e;
    }

private:
    explicit latex_parser(std::string_view s) : m_s(s) {}

    std::string_view m_s;
    size_t m_pos = 0;

    // ── 基础扫描 ────────────────────────────────────────────────────
    bool eof() const { return m_pos >= m_s.size(); }
    char peek() const { return m_pos < m_s.size() ? m_s[m_pos] : '\0'; }

    void skip_ws()
    {
        for (;;) {
            while (m_pos < m_s.size()
                   && std::isspace(static_cast<unsigned char>(m_s[m_pos])))
                ++m_pos;
            // 轻量间距命令：\, \; \! \  \quad
            if (m_pos + 1 < m_s.size() && m_s[m_pos] == '\\') {
                const char n = m_s[m_pos + 1];
                if (n == ',' || n == ';' || n == '!' || n == ' ') { m_pos += 2; continue; }
                if (m_s.substr(m_pos + 1, 4) == "quad") { m_pos += 5; continue; }
            }
            break;
        }
    }

    void expect(char c)
    {
        skip_ws();
        if (peek() != c)
            throw std::invalid_argument(
                std::string("latex_parser: expected '") + c + "' at offset "
                + std::to_string(m_pos));
        ++m_pos;
    }

    bool at_command(std::string_view name) const
    {
        if (m_pos + 1 + name.size() > m_s.size()) return false;
        if (m_s[m_pos] != '\\') return false;
        if (m_s.substr(m_pos + 1, name.size()) != name) return false;
        const size_t after = m_pos + 1 + name.size();
        return after >= m_s.size()
            || !std::isalpha(static_cast<unsigned char>(m_s[after]));
    }

    std::string read_command()
    {
        ++m_pos;   // '\\'
        std::string name;
        while (m_pos < m_s.size()
               && std::isalpha(static_cast<unsigned char>(m_s[m_pos])))
            name += m_s[m_pos++];
        if (name.empty() && m_pos < m_s.size()) name += m_s[m_pos++];   // \, \; \!
        return name;
    }

    static sym::symobject make_function(std::string name, sym::symobject arg)
    {
        std::vector<sym::symobject> v;
        v.push_back(std::move(arg));
        return sym::symobject::function(std::move(name), std::move(v));
    }

    // ── 语法层级：expr → addsub → muldiv → unary → postfix → atom ──

    sym::symobject parse_expr()
    {
        sym::symobject left = parse_addsub();
        skip_ws();
        if (peek() == '=') {                      // 等式（不求解，仅保存结构）
            ++m_pos;
            std::vector<sym::symobject> v;
            v.push_back(std::move(left));
            v.push_back(parse_addsub());
            return sym::symobject::function("eq", std::move(v));
        }
        if (at_command("to")) {                   // x \to 0
            read_command();
            std::vector<sym::symobject> v;
            v.push_back(std::move(left));
            v.push_back(parse_addsub());
            return sym::symobject::function("to", std::move(v));
        }
        return left;
    }

    sym::symobject parse_addsub()
    {
        sym::symobject left = parse_muldiv();
        for (;;) {
            skip_ws();
            if (peek() == '+')      { ++m_pos; left = left + parse_muldiv(); }
            else if (peek() == '-') { ++m_pos; left = left - parse_muldiv(); }
            else break;
        }
        return left;
    }

    bool starts_atom() const
    {
        if (m_pos >= m_s.size()) return false;
        const char c = m_s[m_pos];
        if (c == '\\')
            return !at_command("right") && !at_command("cdot") && !at_command("times")
                && !at_command("to");
        return std::isalnum(static_cast<unsigned char>(c)) || c == '(' || c == '['
            || c == '{' || c == '|';
    }

    // In the body of an integral only, dx or \mathrm{d}x ends the product.
    size_t differential() const {
        const size_t n = m_s.substr(m_pos).starts_with("\\mathrm{d}") ? 10 :
                         (peek() == 'd' ? 1 : 0);
        if (!n) return 0;
        size_t p = m_pos + n;
        while (p < m_s.size() && std::isspace(static_cast<unsigned char>(m_s[p]))) ++p;
        if (p == m_s.size() || !std::isalpha(static_cast<unsigned char>(m_s[p]))) return 0;
        if (n == 1 && p + 1 < m_s.size() && std::isalnum(static_cast<unsigned char>(m_s[p+1]))) return 0;
        return p - m_pos;
    }

    sym::symobject parse_muldiv(bool integral_body = false)
    {
        sym::symobject left = parse_unary();
        for (;;) {
            skip_ws();
            if (integral_body && differential()) break;
            if (peek() == '*') { ++m_pos; left = left * parse_unary(); }
            else if (peek() == '/') { ++m_pos; left = left / parse_unary(); }
            else if (at_command("cdot") || at_command("times")) {
                read_command();
                left = left * parse_unary();
            }
            else if (starts_atom()) { left = left * parse_unary(); }   // 隐式乘法
            else break;
        }
        return left;
    }

    sym::symobject parse_unary()
    {
        skip_ws();
        if (peek() == '-') { ++m_pos; return -parse_unary(); }
        if (peek() == '+') { ++m_pos; return parse_unary(); }
        return parse_postfix();
    }

    sym::symobject parse_postfix()
    {
        sym::symobject base = parse_atom();
        for (;;) {
            skip_ws();
            if (peek() == '^') {
                ++m_pos;
                base = sym::symobject::power(std::move(base), parse_script_arg());
            } else if (peek() == '_') {
                ++m_pos;
                base = attach_subscript(std::move(base), parse_script_arg());
            } else break;
        }
        return base;
    }

    // 上/下标参数的“一段”：{...} 取整组，否则取单个原子（x^2、a_i）
    sym::symobject parse_script_arg()
    {
        skip_ws();
        if (peek() == '{') {
            ++m_pos;
            sym::symobject e = parse_expr();
            expect('}');
            return e;
        }
        return parse_atom();
    }

    // 把下标挂到变量 / 函数上（其他对象不接受下标）
    static sym::symobject attach_subscript(sym::symobject base, sym::symobject sub)
    {
        switch (base.symtype()) {
            case sym::type::variable: {
                auto& v = *std::get<std::shared_ptr<const sym::var_node>>(base.m_value);
                return sym::symobject::variable(v.name, std::move(sub));
            }
            case sym::type::function: {
                auto& f = *std::get<std::shared_ptr<const sym::function_node>>(base.m_value);
                std::vector<sym::symobject> args;
                for (const auto& a : f.args) args.push_back(a.copy());
                std::optional<sym::symobject> sup;
                if (f.superscript) sup = f.superscript->copy();
                return sym::symobject::function(f.name, std::move(args),
                                                std::move(sub), std::move(sup));
            }
            default:
                throw std::invalid_argument("latex_parser: subscript on unsupported object");
        }
    }

    sym::symobject parse_atom()
    {
        skip_ws();
        while (at_command("left")) { read_command(); skip_ws(); }   // \left( 等

        const char c = peek();
        if (c == '\0')
            throw std::invalid_argument("latex_parser: unexpected end of input");

        if (std::isdigit(static_cast<unsigned char>(c))) return parse_number();

        if (c == '(' || c == '[') {
            const char close = (c == '(') ? ')' : ']';
            ++m_pos;
            sym::symobject e = parse_expr();
            skip_ws();
            if (at_command("right")) { read_command(); skip_ws(); }
            if (peek() != close)
                throw std::invalid_argument("latex_parser: missing closing bracket");
            ++m_pos;
            return e;
        }
        if (c == '{') { ++m_pos; sym::symobject e = parse_expr(); expect('}'); return e; }

        if (c == '|') {
            ++m_pos;
            sym::symobject e = parse_expr();
            skip_ws();
            if (at_command("right")) { read_command(); skip_ws(); }
            if (peek() != '|')
                throw std::invalid_argument("latex_parser: missing closing '|'");
            ++m_pos;
            return make_function("abs", std::move(e));
        }

        if (c == '\\') return parse_command_atom();

        if (std::isalpha(static_cast<unsigned char>(c))) {
            ++m_pos;
            return sym::symobject::variable(std::string(1, c));   // 单字母变量
        }

        throw std::invalid_argument(
            std::string("latex_parser: unexpected character '") + c + "'");
    }

    sym::symobject parse_number()
    {
        const size_t start = m_pos;
        while (m_pos < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_pos])))
            ++m_pos;
        bool is_float = false;
        if (m_pos < m_s.size() && m_s[m_pos] == '.') {
            is_float = true;
            ++m_pos;
            while (m_pos < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_pos])))
                ++m_pos;
        }
        std::string text(m_s.substr(start, m_pos - start));
        if (!is_float) return sym::symobject(std::stoll(text));
        // Decimal literals are exact. Explicit C++ floating arguments remain approximate.
        while (text.back() == '0') text.pop_back();
        const auto dot = text.find('.');
        int64_t scale = 1;
        for (size_t i = dot + 1; i < text.size(); ++i) {
            if (scale > INT64_MAX / 10) throw std::out_of_range("latex: decimal scale exceeds int64");
            scale *= 10;
        }
        text.erase(dot, 1);
        sym::symobject n(std::stoll(text));
        if (scale == 1) return n;
        return n / sym::symobject(scale);
    }

    sym::symobject parse_command_atom()
    {
        const std::string name = read_command();

        if (name == "pi") return sym::constants::pi;
        if (name == "mathrm") {
            expect('{');
            expect('e');
            expect('}');
            return sym::constants::e;
        }
        if (name == "frac" || name == "dfrac" || name == "tfrac") {
            sym::symobject num = parse_script_arg();
            sym::symobject den = parse_script_arg();
            return num / den;                                  // divide 节点
        }
        if (name == "sqrt") {
            skip_ws();
            if (peek() == '[') {                               // \sqrt[n]{x} -> x^{1/n}
                ++m_pos;
                sym::symobject index = parse_expr();
                expect(']');
                sym::symobject radicand = parse_script_arg();
                sym::symobject recip = sym::symobject(1) / index;
                return sym::symobject::power(std::move(radicand), std::move(recip));
            }
            return make_function("sqrt", parse_script_arg());
        }
        if (name == "partial") {
            // Display indices are one-based; preserve higher partials in differentiation order.
            std::vector<size_t> indices;
            for (;;) {
                expect('_');
                auto index = parse_script_arg().exact_value();
                if (!index || !index->is_integer() || index->numerator() <= 0 ||
                    uint64_t(index->numerator()) > SIZE_MAX)
                    throw std::invalid_argument("latex: invalid partial derivative index");
                indices.push_back(static_cast<size_t>(index->numerator() - 1));
                skip_ws();
                if (!at_command("partial")) break;
                read_command();
            }
            std::reverse(indices.begin(), indices.end());
            return sym::symobject::partial(parse_atom(), std::move(indices));
        }
        if (name == "operatorname") {
            skip_ws();
            std::string fn_name;
            if (peek() == '{') {
                ++m_pos;
                while (!eof() && peek() != '}') fn_name += m_s[m_pos++];
                expect('}');
            } else {
                while (!eof() && std::isalpha(static_cast<unsigned char>(peek())))
                    fn_name += m_s[m_pos++];
            }
            return parse_function_args(std::move(fn_name));
        }
        if (name == "sum" || name == "prod" || name == "int" || name == "lim")
            return parse_big_operator(name);

        if (sym::find_function_signature(name))                // \sin、\log 等标准函数
            return parse_function_args(name);

        throw std::invalid_argument("latex_parser: unknown command \\" + name);
    }

    // 读可选上下标 + 参数列表：\log_{2}(x)、\sin x、\operatorname{f}(a, b)
    sym::symobject parse_function_args(std::string name)
    {
        size_t primes = 0;
        while (peek() == '\'') { ++primes; ++m_pos; }
        std::optional<sym::symobject> sub, sup;
        for (;;) {
            skip_ws();
            if (peek() == '_')      { ++m_pos; sub = parse_script_arg(); }
            else if (peek() == '^') { ++m_pos; sup = parse_script_arg(); }
            else break;
        }

        std::vector<sym::symobject> args;
        skip_ws();
        if (peek() == '(') {
            ++m_pos;
            for (;;) {
                args.push_back(parse_expr());
                skip_ws();
                if (peek() == ',') { ++m_pos; continue; }
                break;
            }
            expect(')');
        } else {
            args.push_back(parse_postfix());                   // \sin x
        }
        if (primes && (args.size() != 1 || sub || sup || sym::find_function_signature(name)))
            throw std::invalid_argument("latex: prime requires a unary function");
        auto call = sym::symobject::function(std::move(name), std::move(args), std::move(sub));
        if (primes) return sym::symobject::partial(std::move(call), std::vector<size_t>(primes, 0));
        if (sup) return sym::symobject::power(std::move(call), std::move(*sup));
        return call;
    }

    // 大算子：\sum_{i=1}^{n} body —— 上下限入 subscript/superscript，body 作为唯一实参
    sym::symobject parse_big_operator(const std::string& name)
    {
        std::optional<sym::symobject> sub, sup;
        for (;;) {
            skip_ws();
            if (peek() == '_')      { ++m_pos; sub = parse_script_arg(); }
            else if (peek() == '^') { ++m_pos; sup = parse_script_arg(); }
            else break;
        }
        std::vector<sym::symobject> args;
        skip_ws();
        if (!eof()) args.push_back(parse_muldiv(name == "int"));
        if (name == "int" && !args.empty()) {
            if (auto n = differential()) {
                m_pos += n;
                auto variable = parse_atom();
                skip_ws();
                if (peek() == '_') {
                    ++m_pos;
                    variable = attach_subscript(std::move(variable), parse_script_arg());
                }
                return sym::symobject::integral(std::move(args.front()), std::move(variable),
                                                std::move(sub), std::move(sup));
            }
        }
        return sym::symobject::function(name, std::move(args),
                                        std::move(sub), std::move(sup));
    }
};

/// @brief LaTeX 字符串 → symobject 表达式树。仅构造，不化简；非法输入抛 std::invalid_argument。
inline sym::symobject parse_latex(std::string_view text)
{
    return latex_parser::parse(text);
}

} // namespace scl2
