#pragma once
#include "translation.hpp"
#include <optional>

namespace scl2::i18n {
namespace detail {
struct Catalog {
    struct Item {
        std::string name;
        std::wstring value;
    };
    std::unordered_map<TranslationId, Item> items;

    LoadResult insert(std::string name, std::wstring value);
    std::optional<std::wstring_view> find(std::string_view name, TranslationId id,
                                          std::size_t index) const
    {
        auto it = items.find(id);
        if (it == items.end() || it->second.name != name)
            return {};
        std::wstring_view value = it->second.value;
        while (index != 0) {
            const auto end = value.find(L'\0');
            if (end == value.npos)
                return {};
            value.remove_prefix(end + 1);
            --index;
        }
        return value.substr(0, value.find(L'\0'));
    }
};
}

} // namespace scl2::i18n
