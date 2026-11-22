/*
    YAML (YAML Ain't Markup Language) Module for SharedCppLib2

    [SCL_MODULE_STANDARD_SUPPORT]
    YAML_STANDARD: YAML 1.2 (https://yaml.org/spec/1.2/spec.html)
    FEATURE_SUPPORT: {
        block_mappings: supported (string keys)
        block_sequences: supported
        flow_sequences: unsupported ([])
        flow_mappings: unsupported ({})
        block_scalars: unsupported (literal |, folded >, chomping and indentation indicators)
        multiline_quoted_scalars: unsupported
        single_quoted_scalars: partial (doubled quote escaping is unsupported)
        double_quoted_scalars: partial (single-line values and a subset of escapes)
        implicit_scalar_types: partial (decimal numbers, null, booleans including yes/no and on/off)
        comments: supported (discarded on parse; features::comments is currently ignored)
        anchors_and_aliases: partial (parser resolves aliases; export does not preserve anchor declarations)
        complex_mapping_keys: unsupported
        explicit_tags: unsupported (! and !!)
        directives: unsupported (%YAML and %TAG)
        document_markers: unsupported (--- and ...)
        multi_document_streams: unsupported
    }

    [SCL_STANDALONE_MODULE]
    version: 0.2.0
*/

#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <variant>
#include <sstream>
#include <stdexcept>
#include <type_traits>

#ifdef __cpp_lib_generator
    #include <generator>
#endif

using std::nullptr_t;

namespace scl2::yaml {

enum class type : uint8_t {
    null = 0,
    boolean = 1,
    integer = 2,
    floating = 3,
    string = 4,
    array = 5,
    object = 6,
    alias = 7,
};


class value;
class document;
class parser;
class yaml_exporter;

class yaml_exception : public std::runtime_error {
public:
    yaml_exception(const std::string& message) : std::runtime_error("yaml: " + message) {}
};

struct alias_ref {
    std::string name;
    value* target = nullptr; // resolved after parsing
    bool operator==(const alias_ref& other) const { return name == other.name; }
};

// Parser options and reserved flags. See FEATURE_SUPPORT above for syntax coverage.
struct features {
    bool comments      = true;   // Reserved: comments are always stripped.
    bool multi_line    = true;   // Reserved: | and > scalar blocks are unsupported.
    bool anchors       = true;   // &anchor and *alias
    bool tags          = false;  // Reserved: explicit tags are unsupported.
    bool multi_doc     = false;  // Reserved: document separators are unsupported.
};

class value {
    friend class parser;
public:
    value() = default;

    value(std::nullptr_t);
    value(bool b);
    value(int64_t i);
    value(double d);
    value(const std::string& s);
    value(std::string&& s);
    value(const char* s) : value(std::string(s)) {}
    value(const std::vector<value>& arr);

    // Accept any integral or floating type - cast to int64_t or double
    template<typename T,
             typename = std::enable_if_t<(std::is_integral_v<T> || std::is_floating_point_v<T>)
                                         && !std::is_same_v<T, bool>>>
    value(T val) {
        if constexpr (std::is_floating_point_v<T>)
            _value = static_cast<double>(val);
        else
            _value = static_cast<int64_t>(val);
    }
    value(std::vector<value>&& arr);
    value(const std::map<std::string, value>& obj);
    value(std::map<std::string, value>&& obj);

    bool is_null() const;
    bool is_bool() const;
    bool is_int() const;
    bool is_double() const;
    bool is_string() const;
    bool is_array() const;
    bool is_object() const;
    bool is_alias() const;
    const std::string& alias_name() const;

    // Resolve-aware checks: true if is_*(), is_alias()→target, or is_null() (auto-convert)
    bool can_be_array() const;
    bool can_be_object() const;
    bool can_be_string() const;
    bool can_be_bool() const;
    bool can_be_int() const;
    bool can_be_double() const;

    nullptr_t as_null() const;
    bool as_bool() const;
    int64_t as_int() const;
    double as_double() const;
    const std::string& as_string() const;
    const std::vector<value>& as_array() const;
    const std::map<std::string, value>& as_object() const;

    nullptr_t& as_null();
    bool& as_bool();
    int64_t& as_int();
    double& as_double();
    std::string& as_string();
    std::vector<value>& as_array();
    std::map<std::string, value>& as_object();

    const alias_ref& as_alias() const;
    alias_ref& as_alias();

    // for array
#ifdef __cpp_lib_generator
    std::generator<const value&> array_elements() const;
#endif
    value& operator[](size_t index);
    const value& operator[](size_t index) const;
    const value& at(size_t index) const;
    size_t array_size() const;
    void push_back(const value& v);
    void push_back(value&& v);

    // for object
#ifdef __cpp_lib_generator
    std::generator<std::pair<const std::string&, const value&>> object_members() const;
#endif
    bool has_key(const std::string& key) const;
    const value& operator[](const std::string& key) const;
    value& operator[](const std::string& key);
    const value& at(const std::string& key) const;
    size_t object_size() const;
    bool remove_member(const std::string& key);

    // for string
    size_t length() const;

    // universal
    // for array and object, return the size. For string, return length. For other types, return 0.
    size_t size() const;
    void clear(); // clear the value, set it to null

    // pointer

    scl2::yaml::type type() const;

    bool operator==(const value& other) const;
    bool operator!=(const value& other) const { return !(*this == other); }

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
                throw std::runtime_error("yaml: assign_to: value type is not assignable to the target");
            } else if constexpr (std::is_assignable_v<T&, const SRC&>) {
                dest = src;
            } else {
                throw std::runtime_error("yaml: assign_to: value type is not assignable to the target");
            }
        }, _value);
    }

    // alias

    const value& resolve() const;
    value& resolve();

private:
    std::variant<
        std::nullptr_t,
        bool,
        int64_t,
        double,
        std::string,
        std::vector<value>,
        std::map<std::string, value>,
        alias_ref
    > _value;
};


class yaml_exporter {
public:
    struct config {
        int  indent = 2;      // spaces per indent level
        bool compact = false; // minimal whitespace between top-level items
    };

    static const config default_conf;

    std::string toString(const value& v, config cfg = default_conf);

private:
    void writeValue(const value& v, int level);
    void writeMapping(const value& v, int level);
    void writeSequence(const value& v, int level);
    void writeScalar(const value& v);

    bool needsQuoting(const std::string& s);
    std::string escapeDoubleQuoted(const std::string& s);
    std::string indentStr(int level);

    config _cfg;
    std::string _result;
};


class document : public value {
    friend class parser;
public:
    using value::value;
    document() = default;
    explicit document(value&& v) : value(std::move(v)) {}

    static document fromStream(std::istream& input, features feat = {});
    static document fromString(const std::string& input, features feat = {});

    std::string toString(yaml_exporter::config cfg = {}) const;

private:
    std::map<std::string, value*> _anchors;  // anchor table (deferred)
};


class parser {
public:
    // ---- Entry points ----
    static document fromStream(std::istream& input, features feat = {});
    static document fromString(const std::string& input, features feat = {});

    // Streaming: read next document from a persistent stream.
    // Returns true if a document was parsed, false at EOF.
    bool parseNext(std::istream& input, document& out);

    features feat;  // set before parsing

private:
    // ---- Line buffer ----
    std::string _line;
    size_t      _line_pos = 0;    // cursor in current line
    size_t      _line_num = 0;    // current line number (for errors)
    int         _indent_level= 0; // indent of current line
    int         _indent_unit = 0; // indent unit


    // ---- Indent stack (tracks block scopes) ----
    struct indent_frame {
        int         indent_level; // indent level for this scope
        value       container;    // the array/object being built (null until first entry)
        bool        is_mapping;   // true=mapping, false=sequence
        std::string pending_key;  // current key for addValue (inline values)
        std::string parent_key;   // key in parent frame that this frame fills (pop writes back)
        std::string anchor;       // &anchor for the next value added to this frame
    };
    std::vector<indent_frame> _stack;

    // ---- Anchor table ----
    std::map<std::string, value*> _anchors;
    std::vector<alias_ref*> _pending_aliases;

    // ---- Core loop ----
    bool readLine(std::istream& input);
    void parseLine();

    // ---- Dispatching (extend here for new features) ----
    void dispatch_scalar(std::string text);
    void dispatch_mapping_key(const std::string& key);
    void dispatch_sequence_entry();

    // ---- Scalar detection ----
    bool isNull(const std::string& s);
    bool isBool(const std::string& s);
    bool isInteger(const std::string& s);
    bool isDouble(const std::string& s);
    std::string processDoubleQuotedEscapes(const std::string& s);

    // ---- Helpers ----
    int  countIndentLevel();
    void pushIndent(int indent, bool is_mapping);
    void popIndent();
    value& currentContainer();
    void addValue(value&& v);
    std::string stripComments(const std::string& line) const;
};


} // namespace scl2::yaml