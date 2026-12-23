/*
    Json Module for SharedCppLib2

    Yes, it finally comes, json support for SharedCppLib2.
    It won't be simple, but it will be easy to use.

    You can define SCL2_JSON_ENABLE_EXTENSIONS before including this header,
    to enable some builtin features such as data URI and base64 string support.

    Even if they are enabled, they are still within standard JSON format. It just
    make it easier to use in some cases.

    Also check jbt if you want some even more compact storage of json data.

    [SCL_MODULE_STANDARD_SUPPORT]
    JSON_STANDARD: RFC 8259
    FEATURE_SUPPORT: {
        value_types: supported (including scalar roots)
        unicode_escapes: supported (including surrogate pairs)
        numbers: partial (int64 and double; large integers may lose precision)
        duplicate_object_keys: first value retained
        complete_input_validation: partial (text after the first value is ignored)
        comments: extension (SCL2_JSON_ENABLE_COMMENTS)
        binary_and_data_uri_strings: extension (SCL2_JSON_ENABLE_EXTENSIONS)
    }

    [SCL_STANDALONE_MODULE]
    version: 1.12.1
    cpp_generation: cxx17 - cxx23
*/

#pragma once

#if __has_include("memory_limits.hpp")
#include "memory_limits.hpp"
#endif

#include <string>
#include <variant>
#include <vector>
#include <map>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <filesystem>

#ifdef __cpp_lib_generator
    #include <generator>
#endif

#ifdef SCL2_JSON_ENABLE_EXTENSIONS
    #include <cctype> // for std::isxdigit
    #include "bytearray.hpp"
    #include "datauri.hpp"
#endif

using std::nullptr_t;

namespace scl2 {

// Helper: convert a u8 string literal to std::string (C++20 only).
// On MSVC, use with /utf-8 flag or u8"..." prefix:
//   j["name"] = json_value(json_u8(u8"..."));
// * Do not include chinese characters in source, even in comments.
#if defined(__cpp_char8_t) || __cplusplus >= 202002L
inline std::string json_u8(const char8_t* s) {
    return std::string(reinterpret_cast<const char*>(s));
}
#endif

class json_value;
class json;
class json_parser;
class json_exporter;

typedef std::vector<json_value> json_array;
typedef std::map<std::string, json_value> json_object;

enum class json_value_type : uint8_t {
    null = 0,
    boolean = 1,
    integer = 2,
    floating = 3,
    string = 4,
    array = 5,
    object = 6,
#ifdef SCL2_JSON_ENABLE_EXTENSIONS
    bytearray = 7,
    data_uri = 8,
#endif
};
// highest 2 bits in the byte are reserved for mark bits.
// so we can only use 6 bytes, for up to 63 types, which is quite enough for any future
// use in json. we won't need more.

// abstract pointer layer.
class json_pointer {
public:
    json_pointer(const std::string& pointer_str);

    json_value& apply(const json_value& root) const;
    json_value& apply(json_value& root) const;
#if __has_include("memory_limits.hpp")
    using memory_limits_type = memory_limits;
    /// Check the path before copying or splitting it.
    json_pointer(const std::string& path, const memory_limits& limits);
    /// Bounds mutations independently of path parsing.
    json_value& apply(json_value& root, const memory_limits& limits) const;
#endif
    bool contains(const json_value& root) const;

    std::string to_string() const;

private:
    void split_tokens();
    std::string unescape_segment(std::string segment) const;
    json_value& apply_impl(const json_value& current, size_t depth) const;
    json_value& apply_mutable(json_value& root, size_t growth, size_t nodes) const;
    bool contains_impl(const json_value& current, size_t depth) const;

    std::string pointer_str;
    std::vector<std::string> tokens;
};

class json_value {
protected:
    static std::string json_wtoa(const std::wstring& ws);
    static std::wstring json_atow(const std::string& s);
public:
    json_value() = default;

    json_value(std::nullptr_t);
    json_value(bool b);
    json_value(int64_t i);
    json_value(double d);
    json_value(const std::string& s);
    json_value(std::string&& s);
    json_value(const char* s) : json_value(std::string(s)) {}
    json_value(const std::vector<json_value>& arr);
    json_value(std::vector<json_value>&& arr);
    json_value(const std::map<std::string, json_value>& obj);
    json_value(std::map<std::string, json_value>&& obj);

    // Accept any integral or floating type - cast to int64_t or double
    template<typename T,
             typename = std::enable_if_t<(std::is_integral_v<T> || std::is_floating_point_v<T>)
                                         && !std::is_same_v<T, bool>>>
    json_value(T val) {
        if constexpr (std::is_floating_point_v<T>)
            value = static_cast<double>(val);
        else
            value = static_cast<int64_t>(val);
    }

    bool is_null() const;
    bool is_bool() const;
    bool is_int() const;
    bool is_double() const;
    bool is_string() const;
    bool is_array() const;
    bool is_object() const;

    nullptr_t as_null() const;
    bool as_bool() const;
    int64_t as_int() const;
    double as_double() const;
    const std::string& as_string() const;
    const std::vector<json_value>& as_array() const;
    const std::map<std::string, json_value>& as_object() const;

    nullptr_t& as_null();
    bool& as_bool();
    int64_t& as_int();
    double& as_double();
    std::string& as_string();
    std::vector<json_value>& as_array();
    std::map<std::string, json_value>& as_object();

#ifdef SCL2_JSON_ENABLE_EXTENSIONS
    json_value(scl2::bytearray&& ba);
    bool is_bytearray() const;
    const scl2::bytearray& as_bytearray() const;
    scl2::bytearray& as_bytearray();

    json_value(const inline_data_uri& data_uri);
    bool is_data_uri() const;
    const inline_data_uri& as_data_uri() const;
    inline_data_uri& as_data_uri();
#endif

    // for array
#ifdef __cpp_lib_generator
    std::generator<const json_value&> array_elements() const;
#endif
    json_value& operator[](size_t index);
    const json_value& operator[](size_t index) const;
    const json_value& at(size_t index) const;
    size_t array_size() const;
    void push_back(const json_value& v);
    void push_back(json_value&& v);
    bool clear_as_array(); // clear the value, set it to an empty array
    void erase(size_t index); // remove element at index
    bool empty_as_array() const; // check if the value is an array and empty

    json_value& front();
    const json_value& front() const;
    json_value& back();
    const json_value& back() const;
    void pop_back(); // remove last element

    // for object
#ifdef __cpp_lib_generator
    std::generator<std::pair<const std::string&, const json_value&>> object_members() const;
#endif
    bool has_key(const std::string& key) const;
    bool contains(const std::string& key) const { return has_key(key); }
    const json_value& operator[](const std::string& key) const;
    json_value& operator[](const std::string& key);
    const json_value& at(const std::string& key) const;
    size_t object_size() const;
    bool remove_member(const std::string& key);
    bool erase(const std::string& key) { return remove_member(key); }
    bool clear_as_object(); // clear the value, set it to an empty object
    bool empty_as_object() const; // check if the value is an object and empty

    // ── wstring compatibility ────────────────────────────────────────
    json_value(const std::wstring& ws) : json_value(json_wtoa(ws)) {}
    json_value(const wchar_t* ws) : json_value(json_wtoa(std::wstring(ws))) {}

    bool has_key(const std::wstring& key) const { return has_key(json_wtoa(key)); }
    bool contains(const std::wstring& key) const { return has_key(key); }
    const json_value& operator[](const std::wstring& key) const { return (*this)[json_wtoa(key)]; }
    json_value& operator[](const std::wstring& key) { return (*this)[json_wtoa(key)]; }
    bool remove_member(const std::wstring& key) { return remove_member(json_wtoa(key)); }
    bool erase(const std::wstring& key) { return remove_member(key); }

    std::wstring as_wstring() const { return json_atow(as_string()); }

    // for string
    size_t length() const;
    bool empty_as_string() const;

    // universal
    // array & object: size; string: length; other: 0.
    size_t size() const;

    // array & object & string: empty(), null: true, other: false.
    bool empty() const;

    // clear the value, set it to null.
    // If you want to maintain the type, use clear_as_array() or clear_as_object() instead.
    void clear(); 

    // json pointer
    json_value& at_path(const json_pointer& pointer);
    const json_value& at_path(const json_pointer& pointer) const;

    json_value_type type() const;

    bool operator==(const json_value& other) const;
    bool operator!=(const json_value& other) const { return !(*this == other); }

    // ---- assign into a user variable ----
    /// @brief Write this value into @p dest, converting to @p dest's type.
    ///        Works with concrete targets and with std::variant targets (picks
    ///        the matching alternative). @throw std::runtime_error on mismatch.
    template<typename T>
    void assign_to(T& dest) const {
        std::visit([&](const auto& src) {
            using SRC = std::decay_t<decltype(src)>;
            constexpr bool string_exact = std::is_same_v<T, std::string> && std::is_same_v<SRC, std::string>;
            constexpr bool bool_exact   = std::is_same_v<T, bool> && std::is_same_v<SRC, bool>;
            if constexpr (string_exact || bool_exact) {
                dest = src;
            } else if constexpr (std::is_same_v<T, std::string> || std::is_same_v<T, bool>) {
                // never allow narrowing like int -> char (string::operator=(char)) or int -> bool
                throw std::runtime_error("json: assign_to: value type is not assignable to the target");
            } else if constexpr (std::is_assignable_v<T&, const SRC&>) {
                dest = src;
            } else {
                throw std::runtime_error("json: assign_to: value type is not assignable to the target");
            }
        }, value);
    }

private:
    std::variant<
        std::nullptr_t,
        bool,
        int64_t,
        double,
        std::string,
        std::vector<json_value>,
        std::map<std::string, json_value>
#ifdef SCL2_JSON_ENABLE_EXTENSIONS
        , scl2::bytearray
        , inline_data_uri
#endif
    > value;
};


class json : public json_value {
public:
    using json_value::json_value; // inherit constructors

    json() = default;
    json(json_value&& v);

    // static factory functions
    static json fromString(const std::string& str);
#if __has_include("memory_limits.hpp")
    using memory_limits_type = memory_limits;
    static json fromString(const std::string& str, const memory_limits& limits);
#endif
#if __has_include("limited_read.hpp")
    static json fromFile(const std::filesystem::path& path, const memory_limits& limits);
#endif
    static json fromFile(const std::filesystem::path& path);
    static json fromString(const std::wstring& wstr) { return fromString(json_value::json_wtoa(wstr)); }

    std::string toString() const;
    std::string toCompactString() const;
    std::wstring toWString() const { return json_value::json_atow(toString()); }

    // This uses the default format. If you want anything else, do it yourself.
    std::string toFile(const std::filesystem::path& path) const;

    inline json_value& value() { return *this; }
    inline const json_value& value() const { return *this; }

private:
    // this class has no secrets
};

/*
    This class is automatically called by json static factory,
    and user better not use it directly.
*/
class json_parser {
public:
    void parseFromString(const std::string& str_input);
#if __has_include("memory_limits.hpp")
    using memory_limits_type = memory_limits;
    void set_memory_limits(const memory_limits& limits) noexcept { budget.limits = limits; }
#endif
    json&& getResult();

private:
#if __has_include("memory_limits.hpp")
    scl2::detail::parse_budget budget;
#endif
    // helper functions
    void skipWhitespace();
    char peek() const;

    std::string parseJsonString();
    json_value parseJsonValue();
    
    json_value parseNull();
    json_value parseBool();
    json_value parseObject();
    json_value parseArray();
    json_value parseString();
    json_value parseNumber();

    std::pair<std::string, json_value> getNextObject();

    // assert functions
    void jexpect(char c, const char* error_message) const;
    void jexpect(const char* expected, const char* error_message) const;
    bool jcompare(const char* expected) const;
    void jinbound() const;
    void jinbound(const char* error_message) const;
    bool jisdigit(char c) const;

    std::string json_str;
    size_t pos;
    json result_root;
};


class json_exporter {
public:

    enum class indent_style {
        none, // no indentation, all in one line
        space2, // 2 spaces per indent level
        space4, // 4 spaces per indent level
        tab, // 1 tab per indent level
    };

    json_exporter() = default;
    
    static json_exporter compact_exporter();
    static json_exporter inline_exporter();

    std::string exportToString(const json& j);
    std::string exportToCompactString(const json& j);

    // just let user directly set these flags if needed.
    // We aren't multi-threading anyway.
    bool isCompact = false;
    bool isInline = false;
    bool escapeNonAscii = false;  // escape non-ASCII UTF-8 as \uXXXX for max portability
    indent_style indentStyle = indent_style::space4;

private:

    void exportValue(const json_value& value, size_t indentLevel);
    std::string escapeJsonString(const std::string& str);

    void exportKey(const std::string& key, size_t indentLevel);

    void exportNull(const json_value& value, size_t indentLevel);
    void exportBool(const json_value& value, size_t indentLevel);
    void exportObject(const json_value& value, size_t indentLevel);
    void exportArray(const json_value& value, size_t indentLevel);
    void exportString(const json_value& value, size_t indentLevel);
    void exportNumber(const json_value& value, size_t indentLevel);

    void jindent(size_t indentLevel);
    void jnline();
    std::string jquote(const std::string& str);

    size_t indentLevel = 0;
    std::string result_str;
};





} // namespace scl2