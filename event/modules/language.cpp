#include "language.hpp"
#include "i18n.hpp"

namespace scl2::event {

bool language_source::load(const std::wstring& code)
{
    requireOwner();
    if (!m_translator.load(code)) return false;
    language_change change(code);
    languageChanged.emit(change.language);
    application::broadcastEvent(&change);
    return true;
}

} // namespace scl2::event
