/*
    translation - catalog registration, lookup and formatting (see translation.hpp).
    Compile together with translation_lang.cpp.

    [SCL_STANDALONE_MODULE]
    version: 0.1.0
    cpp_generation: cxx23
*/

#include "translation_internal.hpp"
#include <limits>
#include <optional>

namespace scl2::i18n {

namespace {
bool valid_key(std::string_view key)
{
    return !key.empty() && key.front() != '.' && key.back() != '.' &&
           key.find("..") == key.npos &&
           key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == key.npos;
}

// Validation and rendering share one grammar. Inserted arguments are opaque.
template<class Literal, class Slot>
bool scan(std::wstring_view text, Literal literal, Slot slot)
{
    for (std::size_t i = 0; i < text.size();) {
        const auto ch = text[i++];
        if (ch != L'{' && ch != L'}') {
            literal(ch);
        } else if (i < text.size() && text[i] == ch) {
            literal(ch);
            ++i;
        } else {
            const auto start = i - 1;
            if (ch != L'{' || i == text.size() || text[i] < L'0' || text[i] > L'9')
                return false;
            std::size_t n = 0;
            while (i < text.size() && text[i] >= L'0' && text[i] <= L'9') {
                const auto digit = text[i++] - L'0';
                if (n > ((std::numeric_limits<std::size_t>::max)() - digit) / 10)
                    return false;
                n = n * 10 + digit;
            }
            if (i == text.size() || text[i++] != L'}')
                return false;
            slot(n, text.substr(start, i - start));
        }
    }
    return true;
}
}

LoadResult Translator::add_language(std::string language, std::span<const Entry> entries)
{
    auto catalog = std::make_shared<detail::Catalog>();
    catalog->items.reserve(entries.size());
    for (const auto& entry : entries) {
        auto ok = catalog->insert(std::string(entry.name), std::wstring(entry.value));
        if (!ok)
            return ok;
    }
    return publish(std::move(language), std::move(catalog));
}

LoadResult detail::Catalog::insert(std::string name, std::wstring value)
{
    if (!valid_key(name))
        return std::unexpected(Error{"invalid key: " + name});
    if (!scan(value, [](auto) {}, [](auto, auto) {}))
        return std::unexpected(Error{"invalid placeholder in " + name});
    auto [it, added] = items.try_emplace(translation_id(name), name, std::move(value));
    if (!added) {
        if (it->second.name == name)
            return std::unexpected(Error{"duplicate key: " + name});
        return std::unexpected(Error{"translation ID collision: " + it->second.name + " and " + name});
    }
    return {};
}

LoadResult Translator::publish(std::string language, std::shared_ptr<const detail::Catalog> catalog)
{
    if (language.empty())
        return std::unexpected(Error{"empty language tag"});
    std::lock_guard lock(mutex_);
    catalogs_.insert_or_assign(std::move(language), std::move(catalog));
    return {};
}

void Translator::set_language(std::string language)
{
    std::lock_guard lock(mutex_);
    language_ = std::move(language);
}

void Translator::set_locale(std::string locale)
{
    std::lock_guard lock(mutex_);
    locale_ = std::move(locale);
}

Snapshot Translator::snapshot() const
{
    std::lock_guard lock(mutex_);
    Snapshot s;
    s.language_ = language_;
    s.locale_ = locale_.empty() ? language_ : locale_;
    if (auto it = catalogs_.find(language_); it != catalogs_.end())
        s.active_ = it->second;
    if (auto it = catalogs_.find(base_); it != catalogs_.end())
        s.fallback_ = it->second;
    return s;
}

std::wstring Snapshot::resolve(std::string_view name, TranslationId id, std::size_t index,
                               std::span<const detail::Argument> args) const
{
    std::optional<std::wstring_view> text;
    if (active_)
        text = active_->find(name, id, index);
    if (!text && fallback_ && active_ != fallback_)
        text = fallback_->find(name, id, index);
    if (!text)
        return std::wstring(name.begin(), name.end());

    std::wstring result;
    result.reserve(text->size());
    std::vector<std::optional<std::wstring>> cache(args.size());
    scan(*text, [&](wchar_t c) { result += c; }, [&](std::size_t n, std::wstring_view token) {
        if (n >= args.size()) {
            result += token;
            return;
        }
        if (!cache[n])
            cache[n] = args[n](*this);
        result += *cache[n];
    });
    return result;
}

Translator& default_translator()
{
    static Translator instance;
    return instance;
}
} // namespace scl2::i18n
