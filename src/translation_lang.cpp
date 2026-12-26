#include "translation_internal.hpp"
#include <stdexcept>

namespace scl2::i18n {
namespace {
void append_scalar(std::wstring& out, std::uint32_t c)
{
    if (c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
        throw std::invalid_argument("invalid Unicode scalar");
    if constexpr (sizeof(wchar_t) == 2) {
        if (c >= 0x10000) {
            c -= 0x10000;
            out += static_cast<wchar_t>(0xd800 + (c >> 10));
            c = 0xdc00 + (c & 1023);
        }
    }
    out += static_cast<wchar_t>(c);
}
std::wstring decode(std::string_view text, std::size_t& line)
{
    std::wstring out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i++]);
        if (first < 0x80) {
            if (first == '\n')
                ++line;
            out += static_cast<wchar_t>(first);
            continue;
        }
        if (first < 0xc2 || first > 0xf4)
            throw std::invalid_argument("invalid UTF-8 lead byte");
        const unsigned count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        std::uint32_t c = first & (0x3f >> count);
        for (unsigned j = 0; j < count; ++j) {
            if (i == text.size() || (text[i] & 0xc0) != 0x80)
                throw std::invalid_argument("invalid UTF-8 continuation");
            c = (c << 6) | (text[i++] & 0x3f);
        }
        if ((count == 2 && c < 0x800) || (count == 3 && c < 0x10000))
            throw std::invalid_argument("overlong UTF-8 sequence");
        append_scalar(out, c);
    }
    return out;
}

// Only the data subset of a .lang initializer is accepted. No C++ evaluation.
struct Reader {
    std::wstring_view rest;
    std::size_t line = 1;

    bool take(wchar_t c)
    {
        if (!rest.starts_with(c))
            return false;
        rest.remove_prefix(1);
        if (c == L'\n')
            ++line;
        return true;
    }

    wchar_t next()
    {
        if (rest.empty())
            throw Error{"unexpected end of input", line};
        const auto c = rest.front();
        take(c);
        return c;
    }

    void skip()
    {
        while (!rest.empty()) {
            if (take(L' ') || take(L'\t') || take(L'\r') || take(L'\n'))
                continue;
            if (rest.starts_with(L"//")) {
                while (!rest.empty() && next() != L'\n') {}
            } else if (rest.starts_with(L"/*")) {
                rest.remove_prefix(2);
                while (!rest.starts_with(L"*/"))
                    next();
                rest.remove_prefix(2);
            } else {
                break;
            }
        }
    }

    void expect(wchar_t c)
    {
        skip();
        if (!take(c))
            throw Error{std::string("expected ") + static_cast<char>(c), line};
    }

    void escape(std::wstring& out)
    {
        const auto ch = next();
        switch (ch) {
        case L'0':
            if (!rest.empty() && rest.front() >= L'0' && rest.front() <= L'7')
                throw Error{"split adjacent literals after \\0 before an octal digit", line};
            out += L'\0';
            break;
        case L'n': out += L'\n'; break;
        case L'r': out += L'\r'; break;
        case L't': out += L'\t'; break;
        case L'\\': case L'"': case L'\'': case L'?': out += ch; break;
        case L'u': case L'U': {
            std::uint32_t scalar = 0;
            for (int i = 0; i < (ch == L'u' ? 4 : 8); ++i) {
                auto digit = next();
                scalar <<= 4;
                if (digit >= L'0' && digit <= L'9') scalar += digit - L'0';
                else if (digit >= L'a' && digit <= L'f') scalar += digit - L'a' + 10;
                else if (digit >= L'A' && digit <= L'F') scalar += digit - L'A' + 10;
                else throw Error{"invalid Unicode escape", line};
            }
            append_scalar(out, scalar);
            break;
        }
        default: throw Error{"unsupported escape", line};
        }
    }

    LoadResult read(detail::Catalog& catalog)
    {
        take(0xfeff);
        skip();
        while (!rest.empty()) {
            const auto start = line;
            expect(L'{');
            expect(L'"');
            std::string name;
            while (!take(L'"')) {
                const auto c = next();
                if (c > 127)
                    throw Error{"non-ASCII key", line};
                name += static_cast<char>(c);
            }
            expect(L',');
            skip();
            std::wstring value;
            do {
                if (!take(L'L') || !take(L'"'))
                    throw Error{"expected wide string", line};
                while (!take(L'"')) {
                    if (take(L'\\'))
                        escape(value);
                    else if (rest.starts_with(L'\r') || rest.starts_with(L'\n'))
                        throw Error{"newline in string", line};
                    else
                        value += next();
                }
                skip();
            } while (rest.starts_with(L'L'));
            expect(L'}');
            auto result = catalog.insert(std::move(name), std::move(value));
            if (!result) {
                result.error().line = start;
                return result;
            }
            skip();
            if (!rest.empty())
                expect(L',');
            skip();
        }
        return {};
    }
};
}

std::wstring detail::from_utf8(std::string_view text)
{
    std::size_t line = 1;
    return decode(text, line);
}

LoadResult Translator::load_lang(std::string language, std::string_view utf8)
{
    Reader reader{};
    try {
        if (utf8.find('\0') != utf8.npos)
            return std::unexpected(Error{"raw NUL in .lang file"});
        const auto input = decode(utf8, reader.line);
        reader = Reader{input};
        auto catalog = std::make_shared<detail::Catalog>();
        auto result = reader.read(*catalog);
        if (!result)
            return result;
        return publish(std::move(language), std::move(catalog));
    } catch (const Error& error) {
        return std::unexpected(error);
    } catch (const std::invalid_argument& error) {
        return std::unexpected(Error{error.what(), reader.line});
    }
}

LoadResult Translator::load_lang(std::string language, std::span<const std::byte> bytes)
{
    const auto text = bytes.empty() ? std::string_view{} :
        std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return load_lang(std::move(language), text);
}
} // namespace scl2::i18n
