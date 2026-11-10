#include "barcode.hpp"

#include <algorithm>
#include <stdexcept>

namespace scl2::barcode {

const options encoder::default_opt;

namespace {

// ---------------------------------------------------------------- Code 39 --

// Alphabet order is also the mod-43 check value order.
constexpr char CODE39_ALPHABET[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-. $/+%";

// Nine elements per character, MSB = first element, 1 = wide.  Two of the five
// bars and one of the four spaces are wide, which is what makes the symbology
// self-checking.
constexpr uint16_t CODE39_ENCODINGS[43] = {
    0x034, 0x121, 0x061, 0x160, 0x031, 0x130, 0x070, 0x025, 0x124, 0x064, // 0-9
    0x109, 0x049, 0x148, 0x019, 0x118, 0x058, 0x00D, 0x10C, 0x04C, 0x01C, // A-J
    0x103, 0x043, 0x142, 0x013, 0x112, 0x052, 0x007, 0x106, 0x046, 0x016, // K-T
    0x181, 0x0C1, 0x1C0, 0x091, 0x190, 0x0D0, 0x085, 0x184, 0x0C4, 0x0A8, // U-$
    0x0A2, 0x08A, 0x02A,                                                  // / + %
};

// Start / stop character.  Not part of the alphabet: it cannot be data.
constexpr uint16_t CODE39_ASTERISK = 0x094;

int code39_index(char c) {
    for (int i = 0; i < 43; ++i)
        if (CODE39_ALPHABET[i] == c) return i;
    return -1;
}

void append_code39_char(std::vector<uint8_t>& out, uint16_t pattern, int wide) {
    for (int bit = 8; bit >= 0; --bit)
        out.push_back((pattern >> bit) & 1u ? static_cast<uint8_t>(wide) : uint8_t{ 1 });
}

// --------------------------------------------------------------- Code 128 --

// 107 symbols of 11 modules (13 for the stop), three bars and three spaces
// each, always starting with a bar.  103 data symbols, 3 start symbols, 1 stop.
// Values 103 / 104 / 105 are Start A / Start B / Start C, 106 is the stop.
constexpr const char* CODE128_PATTERNS[107] = {
    "11011001100", "11001101100", "11001100110", "10010011000", "10010001100", // 0-4
    "10001001100", "10011001000", "10011000100", "10001100100", "11001001000", // 5-9
    "11001000100", "11000100100", "10110011100", "10011011100", "10011001110", // 10-14
    "10111001100", "10011101100", "10011100110", "11001110010", "11001011100", // 15-19
    "11001001110", "11011100100", "11001110100", "11101101110", "11101001100", // 20-24
    "11100101100", "11100100110", "11101100100", "11100110100", "11100110010", // 25-29
    "11011011000", "11011000110", "11000110110", "10100011000", "10001011000", // 30-34
    "10001000110", "10110001000", "10001101000", "10001100010", "11010001000", // 35-39
    "11000101000", "11000100010", "10110111000", "10110001110", "10001101110", // 40-44
    "10111011000", "10111000110", "10001110110", "11101110110", "11010001110", // 45-49
    "11000101110", "11011101000", "11011100010", "11011101110", "11101011000", // 50-54
    "11101000110", "11100010110", "11101101000", "11101100010", "11100011010", // 55-59
    "11101111010", "11001000010", "11110001010", "10100110000", "10100001100", // 60-64
    "10010110000", "10010000110", "10000101100", "10000100110", "10110010000", // 65-69
    "10110000100", "10011010000", "10011000010", "10000110100", "10000110010", // 70-74
    "11000010010", "11001010000", "11110111010", "11000010100", "10001111010", // 75-79
    "10100111100", "10010111100", "10010011110", "10111100100", "10011110100", // 80-84
    "10011110010", "11110100100", "11110010100", "11110010010", "11011011110", // 85-89
    "11011110110", "11110110110", "10101111000", "10100011110", "10001011110", // 90-94
    "10111101000", "10111100010", "11110101000", "11110100010", "10111011110", // 95-99
    "10111101110", "11101011110", "11110101110", "11010000100", "11010010000", // 100-104
    "11010011100",                                                             // 105 Start C
    "1100011101011",                                                           // 106 stop
};

enum class code_set : uint8_t { a = 0, b = 1, c = 2 };

constexpr int C128_SHIFT  = 98;
constexpr int C128_CODE_C = 99;
constexpr int C128_CODE_B = 100;
constexpr int C128_CODE_A = 101;
constexpr int C128_STOP   = 106;

/// Value of `c` in code set A or B, or -1 when the set cannot represent it.
/// Set A covers ASCII 0..95, set B covers ASCII 32..127.
int code128_value(char c, code_set set) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (set == code_set::b) return u >= 32 && u <= 127 ? u - 32 : -1;
    if (u < 32) return u + 64;
    if (u <= 95) return u - 32;
    return -1;
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }

struct code128_encoded {
    int start = 0;
    std::vector<int> values; // data symbols only, no start / check / stop
};

/// Greedy A/B/C encoder.  Digits are compressed into set C for runs of 6 (4 at
/// the very end, 4 at the start), which is the rule of thumb from the spec;
/// the result may be a symbol or two longer than a full dynamic-programming
/// solution.  A character that the current set cannot hold costs a SHIFT when
/// it is isolated and a code-set switch when more of them follow.
code128_encoded code128_encode(const std::string& data) {
    if (data.empty())
        throw std::invalid_argument("barcode: Code 128 needs at least one character");
    for (char c : data)
        if (static_cast<unsigned char>(c) > 127)
            throw std::invalid_argument("barcode: Code 128 encodes ASCII only (0..127)");

    const size_t n = data.size();
    const auto digit_run = [&](size_t pos) {
        size_t k = pos;
        while (k < n && is_digit(data[k])) ++k;
        return k - pos;
    };

    code128_encoded out;
    code_set cur;
    const size_t run0 = digit_run(0);
    if (run0 >= 4 && run0 % 2 == 0) {
        out.start = 105; // Start C
        cur = code_set::c;
    } else if (static_cast<unsigned char>(data[0]) < 32) {
        out.start = 103; // Start A
        cur = code_set::a;
    } else {
        out.start = 104; // Start B
        cur = code_set::b;
    }

    size_t i = 0;
    while (i < n) {
        if (cur == code_set::c) {
            if (i + 1 < n && is_digit(data[i]) && is_digit(data[i + 1])) {
                out.values.push_back((data[i] - '0') * 10 + (data[i + 1] - '0'));
                i += 2;
                continue;
            }
            // An odd digit left over, or a non-digit: leave C.
            const bool control = static_cast<unsigned char>(data[i]) < 32;
            out.values.push_back(control ? C128_CODE_A : C128_CODE_B);
            cur = control ? code_set::a : code_set::b;
            continue;
        }

        const size_t run = digit_run(i);
        if (run > 0) {
            const size_t threshold = (i + run == n) ? 4 : 6;
            if (run >= threshold) {
                if (run % 2 == 1) {
                    // C takes pairs; park one digit in the current set first.
                    out.values.push_back(code128_value(data[i], cur));
                    ++i;
                    continue;
                }
                out.values.push_back(C128_CODE_C);
                cur = code_set::c;
                continue;
            }
        }

        const int v = code128_value(data[i], cur);
        if (v >= 0) {
            out.values.push_back(v);
            ++i;
            continue;
        }

        // ASCII only, so the other set of A / B can always hold it.
        const code_set other = cur == code_set::a ? code_set::b : code_set::a;
        const int vo = code128_value(data[i], other);
        if (i + 1 == n || code128_value(data[i + 1], cur) >= 0) {
            out.values.push_back(C128_SHIFT);
            out.values.push_back(vo);
        } else {
            out.values.push_back(other == code_set::a ? C128_CODE_A : C128_CODE_B);
            cur = other;
            out.values.push_back(vo);
        }
        ++i;
    }
    return out;
}

int code128_check(const code128_encoded& e) {
    int sum = e.start;
    for (size_t k = 0; k < e.values.size(); ++k)
        sum += static_cast<int>(k + 1) * e.values[k];
    return sum % 103;
}

std::vector<uint8_t> code128_elements(const std::string& data) {
    const code128_encoded e = code128_encode(data);

    std::vector<int> symbols;
    symbols.reserve(e.values.size() + 3);
    symbols.push_back(e.start);
    symbols.insert(symbols.end(), e.values.begin(), e.values.end());
    symbols.push_back(code128_check(e));
    symbols.push_back(C128_STOP);

    std::vector<uint8_t> out;
    for (int s : symbols) {
        const char* p = CODE128_PATTERNS[s];
        while (*p) {
            const char ch = *p;
            size_t run = 0;
            while (p[run] == ch) ++run;
            out.push_back(static_cast<uint8_t>(run));
            p += run;
        }
    }
    return out;
}

// ------------------------------------------------------------------ Code 39 --

std::vector<uint8_t> code39_elements(const std::string& data, int wide, bool checksum) {
    if (data.empty())
        throw std::invalid_argument("barcode: Code 39 needs at least one character");
    if (wide < 2 || wide > 3)
        throw std::invalid_argument("barcode: Code 39 wide_ratio must be 2 or 3");
    for (char c : data) {
        if (c == '*')
            throw std::invalid_argument("barcode: '*' delimits Code 39 and cannot be data");
        if (code39_index(c) < 0)
            throw std::invalid_argument(std::string("barcode: not encodable in Code 39: '") + c + "'");
    }

    std::string payload = data;
    if (checksum) payload += encoder::code39_checksum(data);

    std::vector<uint8_t> out;
    append_code39_char(out, CODE39_ASTERISK, wide);
    for (char c : payload) {
        out.push_back(1); // inter-character gap
        append_code39_char(out, CODE39_ENCODINGS[code39_index(c)], wide);
    }
    out.push_back(1);
    append_code39_char(out, CODE39_ASTERISK, wide);
    return out;
}

// --------------------------------------------------------------- EAN / UPC --

// Seven modules per digit: two bars and two spaces, no element wider than 4.
// L is the odd-parity code, R the even-parity one (the complement of L) and G
// the reverse of R.  A left-hand digit is L or G, a right-hand one is R.
constexpr const char* EAN_L[10] = {
    "0001101", "0011001", "0010011", "0111101", "0100011",
    "0110001", "0101111", "0111011", "0110111", "0001011",
};
constexpr const char* EAN_G[10] = {
    "0100111", "0110011", "0011011", "0100001", "0011101",
    "0111001", "0000101", "0010001", "0001001", "0010111",
};
constexpr const char* EAN_R[10] = {
    "1110010", "1100110", "1101100", "1000010", "1011100",
    "1001110", "1010000", "1000100", "1001000", "1110100",
};

// Which of the six left-hand digits use G, per implied first digit; bit 5 is
// the first left-hand digit.  This is how EAN-13 carries its 13th digit.
constexpr uint8_t EAN_PARITY[10] = {
    0x00, 0x0B, 0x0D, 0x0E, 0x13, 0x19, 0x1C, 0x15, 0x16, 0x1A,
};

// Guard patterns: all of their elements are drawn at full height.
constexpr const char* EAN_START_GUARD  = "101";
constexpr const char* EAN_CENTRE_GUARD = "01010";
constexpr const char* EAN_END_GUARD    = "101";

/// Minimum quiet zone the standard asks for, in modules.  EAN-13 leaves more
/// room on the left because its first digit is printed outside the symbol.
int min_quiet_zone(Standard s) {
    switch (s) {
        case Standard::ean13: return 11;
        case Standard::upca:  return 9;
        case Standard::ean8:  return 7;
        default:              return 10;
    }
}

std::vector<element> to_elements(const std::vector<uint8_t>& widths) {
    std::vector<element> out;
    out.reserve(widths.size());
    for (uint8_t w : widths) out.push_back(element{ w, false });
    return out;
}

void require_digits(const std::string& s) {
    for (char c : s)
        if (!is_digit(c))
            throw std::invalid_argument(std::string("barcode: EAN takes digits only, got '") + c + "'");
}

/// Append the check digit when it is missing, or verify the one that is there.
std::string ean_with_check(const std::string& data, size_t data_len, const char* name) {
    require_digits(data);
    if (data.size() == data_len)
        return data + encoder::ean_check_digit(data);
    if (data.size() == data_len + 1) {
        const char want = encoder::ean_check_digit(data.substr(0, data_len));
        if (data.back() != want)
            throw std::invalid_argument(std::string("barcode: ") + name + " check digit is '" + want
                                        + "', not '" + data.back() + "'");
        return data;
    }
    throw std::invalid_argument(std::string("barcode: ") + name + " takes "
                                + std::to_string(data_len) + " or "
                                + std::to_string(data_len + 1) + " digits");
}

/// Lay the guards and digits out as a module string, then fold it into runs.
/// `left` is the half encoded with L (false) / G (true), `right` the half that
/// is always R.
std::vector<element> ean_assemble(const std::vector<char>& left, const std::vector<bool>& g,
                                  const std::vector<char>& right) {
    std::string bits;
    std::vector<bool> guard;
    const auto emit = [&](const char* pattern, bool is_guard) {
        for (const char* p = pattern; *p; ++p) {
            bits.push_back(*p);
            guard.push_back(is_guard);
        }
    };

    emit(EAN_START_GUARD, true);
    for (size_t i = 0; i < left.size(); ++i) {
        const int d = left[i] - '0';
        emit(g[i] ? EAN_G[d] : EAN_L[d], false);
    }
    emit(EAN_CENTRE_GUARD, true);
    for (char c : right) emit(EAN_R[c - '0'], false);
    emit(EAN_END_GUARD, true);

    std::vector<element> out;
    for (size_t i = 0; i < bits.size();) {
        size_t j = i;
        while (j < bits.size() && bits[j] == bits[i]) ++j;
        out.push_back(element{ static_cast<uint8_t>(j - i), guard[i] });
        i = j;
    }
    return out;
}

std::vector<element> ean13_from_digits(const std::string& digits) {
    const uint8_t parity = EAN_PARITY[digits[0] - '0'];
    std::vector<char> left(digits.begin() + 1, digits.begin() + 7);
    std::vector<char> right(digits.begin() + 7, digits.end());
    std::vector<bool> g(6);
    for (int i = 0; i < 6; ++i) g[i] = (parity >> (5 - i)) & 1u;
    return ean_assemble(left, g, right);
}

std::vector<element> ean13_elements(const std::string& data) {
    return ean13_from_digits(ean_with_check(data, 12, "EAN-13"));
}

std::vector<element> upca_elements(const std::string& data) {
    // A UPC-A is an EAN-13 whose implied first digit is zero, so the bars come
    // out of the same code with one more digit in front.
    return ean13_from_digits("0" + ean_with_check(data, 11, "UPC-A"));
}

std::vector<element> ean8_elements(const std::string& data) {
    const std::string digits = ean_with_check(data, 7, "EAN-8");
    std::vector<char> left(digits.begin(), digits.begin() + 4);
    std::vector<char> right(digits.begin() + 4, digits.end());
    return ean_assemble(left, std::vector<bool>(4, false), right);
}

} // namespace

// ---------------------------------------------------------------------- API --

std::vector<element> encoder::elements(const std::string& data, const options& opt) {
    switch (opt.standard) {
        case Standard::code39:  return to_elements(code39_elements(data, opt.wide_ratio, opt.checksum));
        case Standard::code128: return to_elements(code128_elements(data));
        case Standard::ean13:   return ean13_elements(data);
        case Standard::ean8:    return ean8_elements(data);
        case Standard::upca:    return upca_elements(data);
    }
    throw std::invalid_argument("barcode: unknown standard");
}

scl2::bitmap_1c encoder::generate(const std::string& data, const options& opt) {
    if (opt.module_width < 1)
        throw std::invalid_argument("barcode: module_width must be >= 1");
    if (opt.height < 1)
        throw std::invalid_argument("barcode: height must be >= 1");
    if (opt.quiet_zone < 0)
        throw std::invalid_argument("barcode: quiet_zone must be >= 0");
    if (opt.guard_extension < 0)
        throw std::invalid_argument("barcode: guard_extension must be >= 0");

    const std::vector<element> el = elements(data, opt);
    size_t modules = 0;
    bool has_guard = false;
    for (const element& e : el) {
        modules += e.width;
        has_guard = has_guard || e.guard;
    }

    const auto unit = static_cast<size_t>(opt.module_width);
    const size_t bar_h = static_cast<size_t>(opt.height);
    const size_t ext = has_guard ? static_cast<size_t>(opt.guard_extension) * unit : 0;
    const size_t above = opt.guard_above ? ext : 0;
    const size_t total_h = above + bar_h + ext;

    const auto quiet_in = static_cast<size_t>(std::max(opt.quiet_zone, min_quiet_zone(opt.standard)));
    scl2::bitmap_1c bm((modules + 2 * quiet_in) * unit, total_h);

    size_t x = quiet_in * unit;
    for (size_t k = 0; k < el.size(); ++k) {
        const size_t run = static_cast<size_t>(el[k].width) * unit;
        if (k % 2 == 0) { // even index = bar
            const size_t y0 = el[k].guard ? 0 : above;
            const size_t y1 = el[k].guard ? total_h : above + bar_h;
            for (size_t px = x; px < x + run; ++px)
                for (size_t py = y0; py < y1; ++py)
                    bm.setPixel(px, py, true);
        }
        x += run;
    }
    return bm;
}

char encoder::code39_checksum(const std::string& data) {
    if (data.empty())
        throw std::invalid_argument("barcode: Code 39 needs at least one character");
    int sum = 0;
    for (char c : data) {
        const int index = code39_index(c);
        if (index < 0)
            throw std::invalid_argument(std::string("barcode: not encodable in Code 39: '") + c + "'");
        sum += index;
    }
    return CODE39_ALPHABET[sum % 43];
}

int encoder::code128_checksum(const std::string& data) {
    return code128_check(code128_encode(data));
}

char encoder::ean_check_digit(const std::string& digits) {
    if (digits.empty())
        throw std::invalid_argument("barcode: EAN needs at least one digit");
    require_digits(digits);
    int sum = 0;
    int weight = 3; // the digit left of the check digit weighs 3
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        sum += (*it - '0') * weight;
        weight = weight == 3 ? 1 : 3;
    }
    return static_cast<char>('0' + (10 - sum % 10) % 10);
}

bool encoder::can_encode(const std::string& data, Standard standard) {
    if (data.empty()) return false;
    switch (standard) {
        case Standard::code39:
            for (char c : data)
                if (code39_index(c) < 0) return false;
            return true;
        case Standard::code128:
            for (char c : data)
                if (static_cast<unsigned char>(c) > 127) return false;
            return true;
        case Standard::ean13:
            if (data.size() != 12 && data.size() != 13) return false;
            for (char c : data)
                if (!is_digit(c)) return false;
            return true;
        case Standard::upca:
            if (data.size() != 11 && data.size() != 12) return false;
            for (char c : data)
                if (!is_digit(c)) return false;
            return true;
        case Standard::ean8:
            if (data.size() != 7 && data.size() != 8) return false;
            for (char c : data)
                if (!is_digit(c)) return false;
            return true;
    }
    return false;
}

} // namespace scl2::barcode
