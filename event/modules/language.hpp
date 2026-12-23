#pragma once

#include "base.hpp"

class i18n;

namespace scl2::event {

struct language_change : event {
    explicit language_change(std::wstring code) : language(std::move(code)) {}
    const std::wstring language;
};

/// Load through this object on the translator's thread. The caller owns the translator.
class language_source : public object {
public:
    explicit language_source(::i18n& translator, object* parent = nullptr)
        : object(parent), m_translator(translator) {}

    bool load(const std::wstring& code);
    signal<std::wstring> languageChanged;

private:
    bool canMove() const override { return false; }
    ::i18n& m_translator;
};

} // namespace scl2::event
