// Declarative command-line parser. Link SharedCppLib2::arguments.
// See doc/arguments.md for examples, lifetime and repeated parsing rules.
#pragma once

#include "stringlist.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <charconv>
#include <concepts>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

namespace scl2 {

enum class parse_status { success, help, version, error };
enum class argument_errc {
    none, unknown_option, missing_value, invalid_value, value_out_of_range,
    missing_required, conflicting_options, duplicate_option, unknown_command,
    unexpected_positional, too_few_values
};
enum class nargs { optional, zeroOrMore, oneOrMore };
enum class argument_style { unix_style, windows };

template<class C>
struct basic_parse_result {
    using string_type = std::basic_string<C>;
    parse_status status = parse_status::success;
    argument_errc code = argument_errc::none;
    string_type parameter, value;
    size_t index = string_type::npos; // argv index, including the executable
    string_type message;
    std::vector<string_type> remaining;

    explicit operator bool() const noexcept { return status == parse_status::success; }
    int exitCode() const noexcept { return status == parse_status::error ? 2 : 0; }
};

using parse_result = basic_parse_result<char>;
using wparse_result = basic_parse_result<wchar_t>;

template<class T> struct argument_converter;
template<class C> class basic_arguments;

namespace arg_detail {

template<class C>
std::basic_string<C> ascii(std::string_view s) { return {s.begin(), s.end()}; }

template<class C>
struct names {
    using string = std::basic_string<C>;
    std::vector<string> list;
    names(const C* s) : list{s} {}
    names(string s) : list{std::move(s)} {}
    names(std::initializer_list<string> items) : list(items) {}
};

enum class kind { option, positional, flag, counter, remainder };
enum class repeat { replace, append, reject };

template<class C>
struct occurrence {
    size_t index;
    std::vector<std::basic_string<C>> values;
};

template<class C>
struct spec {
    using string = std::basic_string<C>;
    using occurrences = std::vector<occurrence<C>>;
    basic_arguments<C>* owner = nullptr;
    std::vector<string> aliases, conflicts, dependencies;
    string description, metavar, defaultText, choiceText;
    kind type;
    repeat repetition = repeat::replace;
    size_t minimum = 1, maximum = 1, count = 0;
    bool required = false, global = false, numeric = false;

    virtual ~spec() = default;
    // Prepare writes only after conversion. No target is touched during validation.
    virtual std::any prepare(const occurrences&, basic_parse_result<C>&) = 0;
    virtual void commit(std::any& value) = 0;
};

template<class T> struct shape {
    using element = T;
    static constexpr bool list = false, optional = false;
    static constexpr size_t extent = 0;
};
template<class T> struct shape<std::optional<T>> {
    using element = T;
    static constexpr bool list = false;
    static constexpr size_t extent = 0;
    static constexpr bool optional = true;
};
template<class T, class A> struct shape<std::vector<T, A>> {
    using element = T;
    static constexpr bool list = true, optional = false;
    static constexpr size_t extent = 0;
};
template<class C> struct shape<basic_stringlist<C>> : shape<std::vector<basic_string<C>>> {};
template<class T, size_t N> struct shape<std::array<T, N>> {
    static constexpr bool list = false, optional = false;
    static_assert(N > 0);
    using element = T;
    static constexpr size_t extent = N;
};

template<class T, class C>
T convert(const std::basic_string<C>& s) {
    if constexpr (requires { argument_converter<T>::parse(s); }) {
        return argument_converter<T>::parse(s);
    } else if constexpr (requires(T& t) { t.deserialize(s); }) {
        T t{};
        t.deserialize(s);
        return t;
    } else if constexpr (requires(T& t) { t.deserialise(s); }) {
        T t{};
        t.deserialise(s);
        return t;
    } else if constexpr (std::is_same_v<T, std::basic_string<C>> ||
                         std::is_same_v<T, basic_string<C>> ||
                         std::is_same_v<T, std::filesystem::path>) {
        return T(s);
    } else if constexpr (std::is_same_v<T, bool>) {
        if (s == ascii<C>("true") || s == ascii<C>("1") || s == ascii<C>("yes") || s == ascii<C>("on")) return true;
        if (s == ascii<C>("false") || s == ascii<C>("0") || s == ascii<C>("no") || s == ascii<C>("off")) return false;
    } else if constexpr (std::is_arithmetic_v<T>) {
        std::string text;
        for (C ch : s) {
            if (static_cast<unsigned>(ch) > 127) throw std::invalid_argument("non-ASCII number");
            text.push_back(static_cast<char>(ch));
        }
        T t{};
        auto end = text.data() + text.size();
        auto [p, ec] = std::from_chars(text.data(), end, t);
        if (ec == std::errc::result_out_of_range) throw std::out_of_range("number");
        if (ec == std::errc{} && p == end) return t;
    }
    throw std::invalid_argument("invalid argument");
}

template<class T, class C>
struct binding final : spec<C> {
    using string = std::basic_string<C>;
    using E = typename shape<T>::element;
    std::optional<T> owned, fallback;
    T* target;
    std::function<E(const string&)> converter = convert<E, C>;
    struct check {
        std::function<bool(const T&)> predicate;
        string message;
        argument_errc code;
    };
    std::vector<check> checks;

    explicit binding(T* external) : target(external) {
        if (!target) target = &owned.emplace();
        this->numeric = std::is_arithmetic_v<E> && !std::same_as<E, bool>;
    }

    std::any prepare(const typename spec<C>::occurrences& input, basic_parse_result<C>& result) override {
        T next{};
        auto fail = [&](argument_errc code, string message) {
            result.status = parse_status::error;
            result.code = code;
            result.parameter = this->aliases.front();
            result.message = result.parameter + ascii<C>(": ") + message;
        };
        if (input.empty()) {
            if (fallback) next = *fallback;
            else if (!owned && !shape<T>::optional && this->type != kind::flag && this->type != kind::counter)
                return {};
        } else {
            for (const auto& item : input) {
                result.index = item.index;
                if constexpr (std::same_as<T, bool>) {
                    if (this->type == kind::flag) {
                        next = !fallback.value_or(false);
                        continue;
                    }
                }
                if constexpr (std::integral<T> && !std::same_as<T, bool>) {
                    if (this->type == kind::counter) {
                        if (input.size() > static_cast<size_t>((std::numeric_limits<T>::max)())) {
                            fail(argument_errc::value_out_of_range, ascii<C>("count out of range"));
                            return {};
                        }
                        next = static_cast<T>(input.size());
                        continue;
                    }
                }
                if (this->repetition != repeat::append) next = T{};
                size_t i = 0;
                for (const auto& raw : item.values) {
                    result.value = raw;
                    try {
                        auto value = converter(raw);
                        if constexpr (shape<T>::list) next.push_back(std::move(value));
                        else if constexpr (shape<T>::extent) next[i++] = std::move(value);
                        else next = std::move(value);
                    } catch (const std::out_of_range&) {
                        fail(argument_errc::value_out_of_range, ascii<C>("value out of range"));
                        return {};
                    } catch (const std::exception&) {
                        fail(argument_errc::invalid_value, ascii<C>("invalid value '") + raw + C('\''));
                        return {};
                    }
                }
            }
        }
        if (!input.empty() || fallback) {
            for (const auto& rule : checks) {
                if (!rule.predicate(next)) {
                    fail(rule.code, rule.message);
                    return {};
                }
            }
        }
        result.index = string::npos;
        result.value.clear();
        return std::make_any<T>(std::move(next));
    }

    void commit(std::any& value) override {
        *target = std::move(std::any_cast<T&>(value));
    }
};

// One snapshot per parse. A missing external value has no staged value.
struct staged {
    size_t index;
    std::any value;
    bool provided() const { return index != std::string::npos; }
};

template<class C>
using snapshot = std::map<const spec<C>*, staged>;

enum class relation { atMostOne, exactlyOne, atLeastOne, allOrNone, all, none, predicate };

} // namespace arg_detail

namespace arg_rules {

template<class C>
class expression {
    using state = arg_detail::snapshot<C>;
    using predicate = std::function<bool(const state&)>;
    std::vector<const arg_detail::spec<C>*> refs;
    predicate test;
    friend class basic_arguments<C>;

    static expression combine(expression a, expression b, bool conjunction) {
        a.refs.insert(a.refs.end(), b.refs.begin(), b.refs.end());
        a.test = [left = std::move(a.test), right = std::move(b.test), conjunction](const state& s) {
            return conjunction ? left(s) && right(s) : left(s) || right(s);
        };
        return a;
    }
public:
    expression(const arg_detail::spec<C>* p, predicate fn) : refs{p}, test(std::move(fn)) {}
    friend expression operator!(expression a) {
        a.test = [fn = std::move(a.test)](const state& s) { return !fn(s); };
        return a;
    }
    friend expression operator&&(expression a, expression b) {
        return combine(std::move(a), std::move(b), true);
    }
    friend expression operator||(expression a, expression b) {
        return combine(std::move(a), std::move(b), false);
    }
};

template<class C>
expression<C> implies(expression<C> a, expression<C> b) {
    return !std::move(a) || std::move(b);
}

template<class Handle>
auto present(const Handle& handle) { return handle.present(); }

} // namespace arg_rules

template<class C>
class argument_rule {
    friend class basic_arguments<C>;
    using string = std::basic_string<C>;
    using spec = arg_detail::spec<C>;
    std::optional<arg_rules::expression<C>> condition;
    std::vector<const spec*> members;
    arg_detail::relation relation;
    string text;
public:
    argument_rule& message(string value) { text = std::move(value); return *this; }
};

// Non-owning, copyable handle. Both the parser and any external target must outlive use.
template<class T, class C = char>
class argument_handle {
    template<class, class> friend class argument_handle;
    friend class basic_arguments<C>;
    using string = std::basic_string<C>;
    using E = typename arg_detail::shape<T>::element;
    arg_detail::binding<T, C>* b;
    explicit argument_handle(arg_detail::binding<T, C>* binding) : b(binding) {}

public:
    T& value() { return *b->target; }
    const T& value() const { return *b->target; }
    T& operator*() { return value(); }
    const T& operator*() const { return value(); }
    T* operator->() { return b->target; }
    const T* operator->() const { return b->target; }
    bool provided() const { return count() != 0; }

    arg_rules::expression<C> present() const {
        return {b, [p = b](const auto& state) { return state.at(p).provided(); }};
    }
    // Only explicit inputs and declared defaults participate, never a retained target.
    arg_rules::expression<C> equals(T expected) const requires std::equality_comparable<T> {
        return {b, [p = b, expected = std::move(expected)](const auto& state) {
            const auto& item = state.at(p);
            if (!item.provided() && !p->fallback) return false;
            return std::any_cast<const T&>(item.value) == expected;
        }};
    }
    template<class U>
    argument_rule<C>& conflictsWith(const argument_handle<U, C>& other) {
        return b->owner->atMostOne(*this, other);
    }
    template<class U>
    argument_rule<C>& requiresParameter(const argument_handle<U, C>& other) {
        return requiresAll(other);
    }
    template<class... U>
    argument_rule<C>& requiresAll(const argument_handle<U, C>&... other) {
        static_assert(sizeof...(U) > 0);
        return b->owner->group(arg_detail::relation::all, present(), {other.b...});
    }
    template<class... U>
    argument_rule<C>& requiresAny(const argument_handle<U, C>&... other) {
        static_assert(sizeof...(U) > 0);
        return b->owner->group(arg_detail::relation::atLeastOne, present(), {other.b...});
    }
    size_t count() const { return b->count; }

    argument_handle help(string text) { b->description = std::move(text); return *this; }
    argument_handle metavar(string text) { b->metavar = std::move(text); return *this; }
    argument_handle required(bool on = true) { b->required = on; return *this; }
    argument_handle global() { b->global = true; return *this; }
    argument_handle conflictsWith(string name) { b->conflicts.push_back(std::move(name)); return *this; }
    argument_handle requiresParameter(string name) { b->dependencies.push_back(std::move(name)); return *this; }
    argument_handle rejectDuplicates() { b->repetition = arg_detail::repeat::reject; return *this; }
    argument_handle append() requires arg_detail::shape<T>::list {
        b->repetition = arg_detail::repeat::append;
        return *this;
    }
    argument_handle nargs(size_t n) {
        if (!n || (arg_detail::shape<T>::extent ? n != arg_detail::shape<T>::extent :
                   !arg_detail::shape<T>::list && n != 1) || !b->maximum)
            throw std::invalid_argument("invalid value count for target type");
        b->minimum = b->maximum = n;
        return *this;
    }
    argument_handle nargs(scl2::nargs mode) {
        if (!b->maximum || arg_detail::shape<T>::extent ||
            (!arg_detail::shape<T>::list && mode != scl2::nargs::optional))
            throw std::invalid_argument("invalid variable arity");
        b->minimum = mode == scl2::nargs::oneOrMore ? 1 : 0;
        b->maximum = mode == scl2::nargs::optional ? 1 : string::npos;
        return *this;
    }
    argument_handle defaultValue(T v) {
        if constexpr (requires(std::basic_ostringstream<C>& out) { out << v; }) {
            std::basic_ostringstream<C> out;
            out << std::boolalpha << v;
            b->defaultText = out.str();
        }
        b->fallback = std::move(v);
        return *this;
    }
    argument_handle converter(std::function<E(const string&)> fn) {
        b->converter = std::move(fn);
        return *this;
    }
    argument_handle choices(std::initializer_list<T> values) requires (!std::is_enum_v<T>) {
        return validate([allowed = std::vector<T>(values)](const T& v) {
            return std::find(allowed.begin(), allowed.end(), v) != allowed.end();
        }, arg_detail::ascii<C>("not an allowed choice"));
    }
    template<class Mapping> requires requires(const Mapping& map, string s) {
        { map.from_string(s) } -> std::same_as<std::optional<E>>;
    }
    argument_handle choices(const Mapping& mapping) {
        std::map<string, E> options;
        for (const auto& [value, name] : mapping) options.emplace(name, value);
        return choices(std::move(options));
    }
    argument_handle choices(std::map<string, E> options) {
        b->choiceText.clear();
        for (const auto& [key, unused] : options) {
            if (!b->choiceText.empty()) b->choiceText += C(',');
            b->choiceText += key;
        }
        return converter([map = std::move(options)](const string& raw) {
            auto it = map.find(raw);
            if (it == map.end()) throw std::invalid_argument("unknown choice");
            return it->second;
        });
    }
    argument_handle validate(std::function<bool(const T&)> predicate, string message) {
        b->checks.push_back({std::move(predicate), std::move(message), argument_errc::invalid_value});
        return *this;
    }
    argument_handle range(T low, T high) requires std::totally_ordered<T> {
        if (high < low) throw std::invalid_argument("inverted argument range");
        b->checks.push_back({[low, high](const T& v) { return low <= v && v <= high; },
                             arg_detail::ascii<C>("value outside allowed range"), argument_errc::value_out_of_range});
        return *this;
    }
};

template<class C>
class basic_arguments {
    template<class, class> friend class argument_handle;
    using relation = arg_detail::relation;
    using expression = arg_rules::expression<C>;
    using rule = argument_rule<C>;
    using names = arg_detail::names<C>;
    using spec = arg_detail::spec<C>;
    using kind = arg_detail::kind;
public:
    using string_type = std::basic_string<C>;
    using result_type = basic_parse_result<C>;
    using tokens = std::vector<string_type>;

    explicit basic_arguments(string_type description = {}) : description_(std::move(description)) {}
    basic_arguments(const basic_arguments&) = delete;
    basic_arguments& operator=(const basic_arguments&) = delete;

    template<class T = string_type>
    auto addParameter(names n) { return bind<T>(std::move(n), kind::option, nullptr); }
    template<class T>
    auto addParameter(names n, T& t) { return bind<T>(std::move(n), kind::option, &t); }
    template<class T = string_type>
    auto addPositional(string_type name) { return bind<T>(std::move(name), kind::positional, nullptr); }
    template<class T>
    auto addPositional(string_type name, T& t) { return bind<T>(std::move(name), kind::positional, &t); }
    auto addFlag(names n) { return bind<bool>(std::move(n), kind::flag, nullptr); }
    auto addFlag(names n, bool& t) { return bind<bool>(std::move(n), kind::flag, &t); }
    auto addCount(names n) { return bind<size_t>(std::move(n), kind::counter, nullptr); }
    template<std::integral T> requires (!std::same_as<T, bool>)
    auto addCount(names n, T& t) { return bind<T>(std::move(n), kind::counter, &t); }
    auto addRemainder(string_type name) { return bind<tokens>(std::move(name), kind::remainder, nullptr); }
    auto addRemainder(string_type name, tokens& t) { return bind<tokens>(std::move(name), kind::remainder, &t); }

    template<class... T>
    rule& atMostOne(const argument_handle<T, C>&... h) {
        return group(relation::atMostOne, {}, {h.b...});
    }
    template<class... T>
    rule& exactlyOne(const argument_handle<T, C>&... h) {
        return group(relation::exactlyOne, {}, {h.b...});
    }
    template<class... T>
    rule& atLeastOne(const argument_handle<T, C>&... h) {
        return group(relation::atLeastOne, {}, {h.b...});
    }
    template<class... T>
    rule& allOrNone(const argument_handle<T, C>&... h) {
        return group(relation::allOrNone, {}, {h.b...});
    }
    rule& require(expression predicate) {
        return group(relation::predicate, std::move(predicate), {});
    }

    class conditional {
        friend class basic_arguments;
        basic_arguments& parser;
        expression condition;
        conditional(basic_arguments& p, expression e) : parser(p), condition(std::move(e)) {}
    public:
        template<class... T>
        conditional& require(const argument_handle<T, C>&... h) {
            static_assert(sizeof...(T) > 0);
            parser.group(relation::all, condition, {h.b...});
            return *this;
        }
        template<class... T>
        conditional& forbid(const argument_handle<T, C>&... h) {
            static_assert(sizeof...(T) > 0);
            parser.group(relation::none, condition, {h.b...});
            return *this;
        }
    };
    conditional when(expression predicate) { return conditional(*this, std::move(predicate)); }

    void setStyle(argument_style style);
    void setVersion(string_type text) { version_ = std::move(text); }
    basic_arguments& addCommand(names n, string_type description = {});
    void requireCommand(bool on = true) { requireCommand_ = on; }
    const tokens& commandPath() const { return path_; }
    string_type command() const { return path_.empty() ? string_type{} : path_.front(); }

    // All input forms include the executable name at index 0.
    result_type tryParse(std::span<const string_type> argv);
    result_type parse(std::span<const string_type> argv);
    result_type parseKnown(std::span<const string_type> argv);
    result_type tryParse(int argc, const C* const* argv);
    result_type parse(int argc, const C* const* argv);
    result_type parseKnown(int argc, const C* const* argv);
    result_type tryParse(std::initializer_list<string_type> a) { return tryParse(std::span(a)); }
    result_type parse(std::initializer_list<string_type> a) { return parse(std::span(a)); }
    result_type parseKnown(std::initializer_list<string_type> a) { return parseKnown(std::span(a)); }
    result_type tryParse(const basic_stringlist<C>& a) { return tryParse(tokens(a.begin(), a.end())); }
    result_type parseKnown(const basic_stringlist<C>& a) { return parseKnown(tokens(a.begin(), a.end())); }
    result_type parse(const basic_stringlist<C>& a) { return parse(tokens(a.begin(), a.end())); }
#ifdef _WIN32
    result_type parseProcessArguments();
#endif
    string_type usage() const;
    string_type help() const;

private:
    template<class T>
    argument_handle<T, C> bind(names n, kind type, T* external) {
        auto item = std::make_unique<arg_detail::binding<T, C>>(external);
        item->aliases = std::move(n.list);
        item->type = type;
        item->owner = this;
        if (type == kind::flag || type == kind::counter) item->minimum = item->maximum = 0;
        if constexpr (arg_detail::shape<T>::extent)
            item->minimum = item->maximum = arg_detail::shape<T>::extent;
        if constexpr (arg_detail::shape<T>::list) {
            if (type == kind::positional || type == kind::remainder) item->maximum = string_type::npos;
        }
        if (type == kind::remainder || (type == kind::positional && arg_detail::shape<T>::optional))
            item->minimum = 0;
        auto handle = argument_handle<T, C>(item.get());
        registerSpec(std::move(item));
        return handle;
    }
    rule& group(relation mode, std::optional<expression> condition, std::vector<const spec*> members);
    bool checkRules(const arg_detail::snapshot<C>& state, result_type& result) const;
    std::vector<std::unique_ptr<rule>> rules_;
    void registerSpec(std::unique_ptr<spec> item);
    result_type run(std::span<const string_type> argv, bool allowUnknown);
    string_type normalize(string_type name) const;
    string_type description_, version_, program_ = arg_detail::ascii<C>("program");
    tokens aliases_, path_;
    argument_style style_ = argument_style::unix_style;
    bool requireCommand_ = false;
    basic_arguments* parent_ = nullptr;
    std::vector<std::unique_ptr<spec>> specs_;
    std::vector<std::unique_ptr<basic_arguments>> commands_;
};

extern template class basic_arguments<char>;
extern template class basic_arguments<wchar_t>;
using arguments = basic_arguments<char>;
using warguments = basic_arguments<wchar_t>;

} // namespace scl2
