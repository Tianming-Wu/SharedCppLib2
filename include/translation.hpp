/*
    translation - embedded and runtime .lang catalogs for SharedCppLib2.

    For standalone use, copy translation.hpp, translation_internal.hpp,
    translation.cpp and translation_lang.cpp. Only the optional resource
    adapter in translation_resources.hpp requires the resourced module.

    [SCL_STANDALONE_MODULE]
    version: 0.1.0
    cpp_generation: cxx23
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace scl2::i18n {

using TranslationId = std::uint64_t;

constexpr TranslationId translation_id(std::string_view name) noexcept
{
    TranslationId hash = 14695981039346656037ULL;
    for (unsigned char c : name)
        hash = (hash ^ c) * 1099511628211ULL;
    return hash;
}

// Views are borrowed only until add_language() returns.
struct Entry {
    std::string_view name;
    std::wstring_view value;

    template<std::size_t N, std::size_t M>
    constexpr Entry(const char (&key)[N], const wchar_t (&text)[M])
        : name(key, N - 1), value(text, M - 1) {}
    constexpr Entry(std::string_view key, std::wstring_view text) : name(key), value(text) {}
};

template<std::size_t N>
constexpr bool unique_ids(const Entry (&entries)[N])
{
    std::size_t slots[2 * N + 1]{};
    for (std::size_t i = 0; i < N; ++i) {
        const auto id = translation_id(entries[i].name);
        auto pos = id % (2 * N + 1);
        while (slots[pos]) {
            if (translation_id(entries[slots[pos] - 1].name) == id)
                return false;
            pos = (pos + 1) % (2 * N + 1);
        }
        slots[pos] = i + 1;
    }
    return true;
}

struct Error {
    std::string reason;
    std::size_t line = 0; // 1-based for .lang input
};
using LoadResult = std::expected<void, Error>;

class Message;
class Snapshot;
namespace detail {
struct Catalog;
using Argument = std::function<std::wstring(const Snapshot&)>;
std::wstring from_utf8(std::string_view text);
}

class Key {
public:
    consteval explicit Key(std::string_view name) : name_(name), id_(translation_id(name)) {}
    constexpr Key operator[](std::size_t index) const
    {
        auto copy = *this;
        copy.index_ = index;
        return copy;
    }
    template<class... Args> Message operator()(Args&&... args) const;

private:
    friend class Message;
    friend class Snapshot;
    std::string_view name_;
    TranslationId id_;
    std::size_t index_ = 0;
};

namespace literals {
consteval Key operator""_tr(const char* name, std::size_t size)
{
    return Key(std::string_view(name, size));
}
}

class Message {
public:
    explicit Message(Key key) : name_(key.name_), id_(key.id_), index_(key.index_) {}
    explicit Message(std::string_view name, std::size_t index = 0)
        : name_(name), id_(translation_id(name)), index_(index) {}

    template<class... Args> Message operator()(Args&&... args) const;

private:
    friend class Snapshot;
    friend class Key;
    template<class... Args> void bind(Args&&... args);
    std::string name_;
    TranslationId id_;
    std::size_t index_;
    std::vector<detail::Argument> args_;
};

// One stable view for an entire render, including nested arguments.
class Snapshot {
public:
    std::string_view language() const noexcept { return language_; }
    std::string_view locale() const noexcept { return locale_; }
    std::wstring tr(Key key) const { return resolve(key.name_, key.id_, key.index_, {}); }
    std::wstring tr(const Message& msg) const
    {
        return resolve(msg.name_, msg.id_, msg.index_, msg.args_);
    }
    std::wstring tr(std::string_view name, std::size_t index = 0) const
    {
        return resolve(name, translation_id(name), index, {});
    }

private:
    friend class Translator;
    std::wstring resolve(std::string_view, TranslationId, std::size_t,
                         std::span<const detail::Argument>) const;
    std::string language_, locale_;
    std::shared_ptr<const detail::Catalog> active_, fallback_;
};

class Translator {
public:
    explicit Translator(std::string base = "en-US") : base_(std::move(base)), language_(base_) {}
    [[nodiscard]] LoadResult add_language(std::string language, std::span<const Entry> entries);
    [[nodiscard]] LoadResult load_lang(std::string language, std::string_view utf8);
    [[nodiscard]] LoadResult load_lang(std::string language, std::span<const std::byte> bytes);
    void set_language(std::string language);
    void set_locale(std::string locale); // empty follows language
    Snapshot snapshot() const;

    template<class... Args> std::wstring tr(Args&&... args) const
    {
        return snapshot().tr(std::forward<Args>(args)...);
    }

private:
    LoadResult publish(std::string language, std::shared_ptr<const detail::Catalog> catalog);
    mutable std::mutex mutex_;
    std::string base_, language_, locale_;
    std::unordered_map<std::string, std::shared_ptr<const detail::Catalog>> catalogs_;
};

Translator& default_translator();

template<class... Args> std::wstring tr(Args&&... args)
{
    return default_translator().tr(std::forward<Args>(args)...);
}

namespace detail {
template<class T> Argument capture(T&& value)
{
    using V = std::remove_cvref_t<T>;
    if constexpr (std::is_same_v<V, Key> || std::is_same_v<V, Message>) {
        return [msg = std::forward<T>(value)](const Snapshot& s) { return s.tr(msg); };
    } else if constexpr (requires(const V& obj, std::string_view loc) { format_argument(obj, loc); }) {
        return [obj = std::forward<T>(value)](const Snapshot& s) {
            return format_argument(obj, s.locale());
        };
    } else if constexpr (std::is_arithmetic_v<V>) {
        return [value](const Snapshot&) { return std::to_wstring(value); };
    } else {
        // Copy views, C strings and xstring at binding time.
        std::wstring text;
        if constexpr (std::is_pointer_v<V>) {
            if (!value)
                return [](const Snapshot&) { return std::wstring{}; };
        }
        if constexpr (requires { value.w(); })
            text = value.w();
        else if constexpr (std::is_convertible_v<T, std::wstring_view>)
            text = std::wstring_view(value);
        else if constexpr (std::is_convertible_v<T, std::u8string_view>) {
            const std::u8string_view bytes(value);
            if (!bytes.empty())
                text = from_utf8({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
        }
        else
            text = from_utf8(std::string_view(value));
        return [text = std::move(text)](const Snapshot&) { return text; };
    }
}
}

template<class... Args> void Message::bind(Args&&... args)
{
    args_.reserve(sizeof...(args));
    (args_.push_back(detail::capture(std::forward<Args>(args))), ...);
}

template<class... Args> Message Message::operator()(Args&&... args) const
{
    Message result(name_, index_);
    result.bind(std::forward<Args>(args)...);
    return result;
}

template<class... Args> Message Key::operator()(Args&&... args) const
{
    Message result(*this);
    result.bind(std::forward<Args>(args)...);
    return result;
}

} // namespace scl2::i18n
