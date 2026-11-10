/*
    Barcode module for SharedCppLib2.

    Linear (1D) barcode encoders. Like the qrcode module, this only produces
    1-bit matrices (bitmap_1c); scaling, file output and the human-readable
    text under the bars are left to the caller (the library has no font
    renderer).

    Implemented symbologies:
      - Code 39  (ISO/IEC 16388): digits, A-Z and - . space $ / + %  (43 chars)
      - Code 128 (ISO/IEC 15417): full ASCII via code sets A / B / C
      - EAN-13 (ISO/IEC 15420): 13 digits, or 12 without the check digit
      - UPC-A  (ISO/IEC 15420): 12 digits, or 11 without the check digit
        (the same bars as an EAN-13 with a leading zero)
      - EAN-8  (ISO/IEC 15420): 8 digits, or 7 without the check digit

    Code 39 and 128 are variable length and carry a mandatory (128) or
    optional (39) check character.  The EAN / UPC family is fixed length with a
    mandatory mod-10 check digit, and its guard patterns are printed taller
    than the data bars — that is what `element::guard` and
    `options::guard_extension` are for.

    Decoding is not implemented; the module only encodes.
*/

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "bitmap.hpp"

namespace scl2::barcode {

enum class Standard : uint8_t {
    code39 = 1,
    code128 = 2,
    ean13 = 3, // 13 digits, or 12 without the check digit
    ean8 = 4,  // 8 digits, or 7 without the check digit
    upca = 5,  // 12 digits, or 11 without the check digit
};

/// One horizontal run of modules.  Consecutive elements alternate between bar
/// and space, starting with a bar.
struct element {
    uint8_t width = 1;   // run length in modules
    bool guard = false;  // part of a guard pattern: drawn taller than the data bars
};

struct options {
    Standard standard = Standard::code128;
    int module_width = 2;     // pixels per narrow module (>= 1)
    int height = 50;          // data bar height in pixels (>= 1)
    int quiet_zone = 10;      // minimum quiet zone in modules, on each side
    int wide_ratio = 3;       // Code 39 only: wide element width in modules (2 or 3)
    bool checksum = false;    // Code 39 only: append the mod-43 check character
    int guard_extension = 5;  // EAN / UPC only: how far guard bars stick out, in modules
    bool guard_above = false; // EAN / UPC only: extend above the data bars as well
};

class encoder {
public:
    static const options default_opt;

    /// @brief Encode `data` and return the barcode image, quiet zones included.
    /// Data bars start at the top row and span `height` pixels; guard bars span
    /// the whole image, which is taller by `guard_extension` modules.
    static scl2::bitmap_1c generate(const std::string& data, const options& opt = default_opt);

    /// @brief The modules as alternating bar / space runs, starting with a bar.
    /// No quiet zone; the check character is included where the symbology
    /// requires it (Code 128, EAN / UPC) or where opt.checksum asks for it
    /// (Code 39).
    static std::vector<element> elements(const std::string& data, const options& opt = default_opt);

    /// @brief Code 39 mod-43 check character (not the whole symbol).
    static char code39_checksum(const std::string& data);

    /// @brief Code 128 mod-103 check symbol value, for the encoding that
    /// `elements()` would produce for the same data.
    static int code128_checksum(const std::string& data);

    /// @brief Mod-10 check digit of a GTIN digit string that does not include
    /// it yet (12 digits for an EAN-13, 11 for a UPC-A, 7 for an EAN-8; any
    /// length works, the weights only alternate).
    static char ean_check_digit(const std::string& digits);

    /// @brief Whether `data` can be encoded in `standard` as given.
    static bool can_encode(const std::string& data, Standard standard);
};

} // namespace scl2::barcode
