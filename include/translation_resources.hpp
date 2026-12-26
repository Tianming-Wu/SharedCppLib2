#pragma once

#include "resourced.hpp"
#include "translation.hpp"

namespace scl2::i18n {

// Both ResourcePack and ResourceView expose view(). The pack can be released
// immediately afterwards, even if a snapshot outlives the translator.
template<class Pack>
LoadResult load_resource(Translator& translator, const Pack& pack, std::string language,
                         std::string_view path = {})
{
    const std::string file = path.empty() ? language + ".lang" : std::string(path);
    const auto bytes = pack.view(file);
    if (!bytes)
        return std::unexpected(Error{"resource not found: " + file});
    auto result = translator.load_lang(std::move(language), std::span(bytes->data(), bytes->size()));
    if (!result)
        result.error().reason = file + ": " + result.error().reason;
    return result;
}

} // namespace scl2::i18n
