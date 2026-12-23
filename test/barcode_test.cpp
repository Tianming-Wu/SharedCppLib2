#include <iostream>
#include <string>
#include <vector>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

#include <barcode.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

static size_t sum_of(const std::vector<scl2::barcode::element>& v) {
    size_t s = 0;
    for (const auto& e : v) s += e.width;
    return s;
}

static bool equals(const std::vector<scl2::barcode::element>& got, const std::vector<uint8_t>& want) {
    if (got.size() != want.size()) return false;
    for (size_t i = 0; i < got.size(); ++i)
        if (got[i].width != want[i]) return false;
    return true;
}

static std::string render(const std::vector<scl2::barcode::element>& v) {
    std::string s;
    for (const auto& e : v) { s += std::to_string(e.width); s += e.guard ? "* " : " "; }
    return s;
}

/// Run `f` and report whether it refused the input with std::invalid_argument.
template <typename F>
static bool refuses(F&& f) {
    try {
        f();
    } catch (const std::invalid_argument&) {
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] wrong exception type: " << e.what() << std::endl;
        return false;
    }
    return false;
}

static void run_tests() {
    using scl2::barcode::Standard;
    using scl2::barcode::encoder;

    // ---- Code 39: element widths ----
    {
        scl2::barcode::options opt;
        opt.standard = Standard::code39;
        opt.wide_ratio = 3;

        // '*' = nwnnwnwnn, 'A' = wnnnnwnnw, one narrow gap between characters.
        const std::vector<uint8_t> want = {
            1, 3, 1, 1, 3, 1, 3, 1, 1,   // *
            1,                           // gap
            3, 1, 1, 1, 1, 3, 1, 1, 3,   // A
            1,                           // gap
            1, 3, 1, 1, 3, 1, 3, 1, 1,   // *
        };
        auto got = encoder::elements("A", opt);
        CHECK(equals(got, want), "code39 \"A\" elements: " + (equals(got, want) ? std::string("ok") : render(got)));
        CHECK(sum_of(got) == 47, "code39 \"A\" is 47 modules wide (wide_ratio 3)");

        opt.wide_ratio = 2;
        auto narrow = encoder::elements("A", opt);
        CHECK(sum_of(narrow) == 38, "code39 \"A\" is 38 modules wide (wide_ratio 2)");
        CHECK(narrow.size() == 29, "code39 \"A\" has 29 elements regardless of wide_ratio");

        opt.wide_ratio = 3;
        auto hello = encoder::elements("HELLO", opt);
        CHECK(hello.size() == 7 * 9 + 6, "code39 \"HELLO\" has 7 chars * 9 + 6 gaps elements");
        CHECK(sum_of(hello) == 7 * 15 + 6, "code39 \"HELLO\" is 111 modules wide");
        CHECK(!hello[0].guard, "code39 has no guard elements");

        opt.checksum = true;
        auto checked = encoder::elements("HELLO", opt);
        CHECK(checked.size() == 8 * 9 + 7, "code39 checksum adds one character");
        CHECK(sum_of(checked) == 8 * 15 + 7, "code39 checksum adds 15 modules + a gap");
    }

    // ---- Code 39: mod-43 check character ----
    {
        CHECK(encoder::code39_checksum("CODE39") == 'W', "code39 checksum of \"CODE39\" is 'W'");
        CHECK(encoder::code39_checksum("0") == '0', "code39 checksum of \"0\" is '0' (value 0)");
        CHECK(encoder::code39_checksum("A") == 'A', "code39 checksum of \"A\" is 'A' (value 10)");
    }

    // ---- Code 39: rejected input ----
    {
        bool threw = false;
        try { scl2::barcode::options o; o.standard = Standard::code39; encoder::elements("hello", o); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "code39 rejects lowercase");

        threw = false;
        try { scl2::barcode::options o; o.standard = Standard::code39; encoder::elements("A*B", o); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "code39 rejects '*' in data");

        threw = false;
        try { scl2::barcode::options o; o.standard = Standard::code39; encoder::elements("", o); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "code39 rejects empty data");
    }

    // ---- Code 128: the encoding of one character ----
    {
        // Start B (104) = 11010010000, 'A' (value 33) = 10100011000,
        // check = (104 + 33) % 103 = 34 = 10001011000, stop = 1100011101011.
        const std::vector<uint8_t> want = {
            2, 1, 1, 2, 1, 4,            // start B
            1, 1, 1, 3, 2, 3,            // 'A'
            1, 3, 1, 1, 2, 3,            // check
            2, 3, 3, 1, 1, 1, 2,         // stop (13 modules)
        };
        auto got = encoder::elements("A");
        CHECK(equals(got, want), "code128 \"A\" elements: " + (equals(got, want) ? std::string("ok") : render(got)));
        CHECK(sum_of(got) == 46, "code128 \"A\" is 3 * 11 + 13 = 46 modules wide");
    }

    // ---- Code 128: check symbol ----
    {
        CHECK(encoder::code128_checksum("X00Y") == 56,
              "code128 \"X00Y\" check symbol is 56 (Wikipedia example)");
        CHECK(encoder::code128_checksum("12345678") == 47, "code128 \"12345678\" check symbol is 47");
    }

    // ---- Code 128: set C for digit runs ----
    {
        auto got = encoder::elements("12345678");
        CHECK(got.size() == 6 * 6 + 7, "code128 \"12345678\": start + 4 pairs + check + stop");
        CHECK(sum_of(got) == 6 * 11 + 13, "code128 \"12345678\" is 79 modules wide");

        // A short digit run stays in set B: start B + 4 chars + check + stop.
        auto short_run = encoder::elements("X00Y");
        CHECK(short_run.size() == 6 * 6 + 7, "code128 \"X00Y\": 4 characters in set B");
    }

    // ---- Code 128: A / B switching for control characters ----
    {
        // Start B, 'A', then two controls that only set A has -> CODE A.
        // values: 104, 33, 101, 65, 66 -> check = 798 % 103 = 77
        CHECK(encoder::code128_checksum(std::string("A") + "\x01\x02") == 77,
              "code128 switches to set A for a run of control characters");
        // Start B, 'A', then one control -> SHIFT (98) keeps set B.
        // values: 104, 33, 98, 65, 58 -> check = 760 % 103 = 39
        CHECK(encoder::code128_checksum(std::string("A") + "\x01" + "Z") == 39,
              "code128 shifts for a single character outside the current set");
        CHECK(encoder::elements(std::string("A") + "\x01" + "Z").size() == 6 * 6 + 7,
              "code128 SHIFT costs one extra symbol");

        // Starting with a control character selects start A.
        CHECK(encoder::code128_checksum(std::string("\x01") + "AB") == 27,
              "code128 starts in set A when the first character is a control code");
    }

    // ---- Code 128: rejected input ----
    {
        bool threw = false;
        try { encoder::elements(std::string("\x80")); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "code128 rejects non-ASCII");

        threw = false;
        try { encoder::elements(""); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "code128 rejects empty data");
    }

    // ---- generate: quiet zone, module width, height ----
    {
        scl2::barcode::options opt; // code128, module_width 2, height 50, quiet 10
        auto bm = encoder::generate("A", opt);

        CHECK(bm.width() == (46 + 2 * 10) * 2, "generate width = (modules + 2 * quiet) * module_width = 132");
        CHECK(bm.height() == 50, "generate height = options.height");

        bool quiet_clean = true;
        for (size_t x = 0; x < 20; ++x)
            for (size_t y = 0; y < bm.height(); ++y)
                if (bm.getPixel(x, y)) quiet_clean = false;
        CHECK(quiet_clean, "left quiet zone is blank");

        bool tail_clean = true;
        for (size_t x = bm.width() - 20; x < bm.width(); ++x)
            for (size_t y = 0; y < bm.height(); ++y)
                if (bm.getPixel(x, y)) tail_clean = false;
        CHECK(tail_clean, "right quiet zone is blank");

        // Start B begins with two dark modules.
        CHECK(bm.getPixel(20, 0) && bm.getPixel(23, bm.height() - 1), "first bar starts at the quiet zone edge");
        CHECK(!bm.getPixel(24, 0), "the bar is 2 modules (4 px) wide, not more");

        // Bars span the full height.
        bool full_height = true;
        for (size_t x = 20; x < 24; ++x)
            for (size_t y = 1; y < bm.height(); ++y)
                if (!bm.getPixel(x, y)) full_height = false;
        CHECK(full_height, "bars span the full height");

        // The stop pattern ends with a bar, so the last module before the quiet
        // zone is dark; the quiet zone itself already checked above.
        CHECK(bm.getPixel(bm.width() - 21, 0), "stop pattern ends with a dark bar");
    }

    // ---- generate: Code 39 ----
    {
        scl2::barcode::options opt;
        opt.standard = Standard::code39;
        auto bm = encoder::generate("HELLO", opt);
        CHECK(bm.width() == (111 + 2 * 10) * 2, "code39 \"HELLO\" generate width = 131 modules * 2 px");
        CHECK(bm.height() == opt.height, "code39 generate height follows options");
    }

    // ---- EAN / UPC: check digit ----
    {
        CHECK(encoder::ean_check_digit("400638133393") == '1', "EAN-13 check digit of 400638133393 is 1");
        CHECK(encoder::ean_check_digit("7351353") == '7', "EAN-8 check digit of 7351353 is 7");
        CHECK(encoder::ean_check_digit("03600029145") == '2', "UPC-A check digit of 03600029145 is 2");
    }

    // ---- EAN-13: structure and guard patterns ----
    {
        scl2::barcode::options opt;
        opt.standard = Standard::ean13;
        auto el = encoder::elements("5901234123457", opt);

        CHECK(sum_of(el) == 95, "EAN-13 is 95 modules wide");
        CHECK(el.size() == 3 + 6 * 4 + 5 + 6 * 4 + 3,
              "EAN-13 has 59 elements: 3 guards + 24 + 5 + 24 + 3 (each digit is 4 elements)");

        size_t guards = 0;
        for (const auto& e : el) guards += e.guard ? 1 : 0;
        CHECK(guards == 3 + 5 + 3, "EAN-13 marks 11 guard elements (start, centre, end)");

        // Start guard 101 -> three 1-module runs, all guards.
        CHECK(el[0].width == 1 && el[1].width == 1 && el[2].width == 1, "start guard is 1 0 1");
        CHECK(el[0].guard && el[1].guard && el[2].guard, "start guard elements are guarded");
        CHECK(!el[3].guard, "the first digit is not guarded");

        // UPC-A is an EAN-13 whose implied first digit is zero, so the bars
        // must be identical to those of "0" + the UPC-A digits.
        scl2::barcode::options upc_opt;
        upc_opt.standard = Standard::upca;
        auto upc = encoder::elements("036000291452", upc_opt);
        auto as_ean = encoder::elements("0036000291452", opt);
        CHECK(sum_of(upc) == 95, "UPC-A is a 95-module symbol too");
        bool same = upc.size() == as_ean.size();
        for (size_t i = 0; same && i < upc.size(); ++i)
            same = upc[i].width == as_ean[i].width && upc[i].guard == as_ean[i].guard;
        CHECK(same, "UPC-A bars equal the EAN-13 bars of the same digits");
    }

    // ---- EAN / UPC: the check digit is appended or verified ----
    {
        scl2::barcode::options opt;
        opt.standard = Standard::ean13;
        auto with = encoder::elements("5901234123457", opt);
        auto without = encoder::elements("590123412345", opt);
        bool same = with.size() == without.size();
        for (size_t i = 0; same && i < with.size(); ++i)
            same = with[i].width == without[i].width;
        CHECK(same, "a 12-digit EAN-13 gets its check digit appended");

        CHECK(refuses([&] { encoder::elements("5901234123450", opt); }),
              "a wrong EAN-13 check digit is refused");
        CHECK(refuses([&] { encoder::elements("59012341234X", opt); }),
              "EAN rejects non-digits");
        CHECK(refuses([&] { encoder::elements("59012341234", opt); }),
              "EAN-13 rejects 11 digits (too short to gain a check digit)");

        scl2::barcode::options upc_opt;
        upc_opt.standard = Standard::upca;
        auto upc_short = encoder::elements("03600029145", upc_opt);
        auto upc_full = encoder::elements("036000291452", upc_opt);
        same = upc_short.size() == upc_full.size();
        for (size_t i = 0; same && i < upc_full.size(); ++i)
            same = upc_short[i].width == upc_full[i].width;
        CHECK(same, "an 11-digit UPC-A gets its check digit appended");
        CHECK(refuses([&] { encoder::elements("036000291453", upc_opt); }),
              "a wrong UPC-A check digit is refused");
    }

    // ---- EAN-8 ----
    {
        scl2::barcode::options opt;
        opt.standard = Standard::ean8;
        auto el = encoder::elements("7351353", opt);
        CHECK(sum_of(el) == 67, "EAN-8 is 67 modules wide");
        CHECK(el.size() == 3 + 4 * 4 + 5 + 4 * 4 + 3, "EAN-8 has 43 elements");

        auto given = encoder::elements("73513537", opt);
        bool same = given.size() == el.size();
        for (size_t i = 0; same && i < el.size(); ++i)
            same = given[i].width == el[i].width;
        CHECK(same, "an 8-digit EAN-8 is accepted as given");
    }

    // ---- EAN: guard bars are drawn taller ----
    {
        scl2::barcode::options opt;
        opt.standard = Standard::ean13;
        const size_t unit = static_cast<size_t>(opt.module_width);
        const size_t ext = static_cast<size_t>(opt.guard_extension) * unit;
        const size_t quiet = 11; // EAN-13 minimum, above the default 10

        auto bm = encoder::generate("5901234123457", opt);
        CHECK(bm.height() == static_cast<size_t>(opt.height) + ext,
              "EAN image is taller by guard_extension below the data bars");
        CHECK(bm.width() == (95 + 2 * quiet) * unit,
              "EAN-13 raises the quiet zone to its own 11 modules");
        CHECK(bm.getPixel(quiet * unit, bm.height() - 1), "the start guard reaches the bottom");

        // Find the first data bar and check that it stops at the data height.
        auto el = encoder::elements("5901234123457", opt);
        size_t module_x = 0;
        for (size_t i = 0; i < el.size(); ++i) {
            if (i % 2 == 0 && !el[i].guard) break;
            module_x += el[i].width;
        }
        const size_t px = (quiet + module_x) * unit;
        CHECK(bm.getPixel(px, 0), "data bar is dark at the top");
        CHECK(!bm.getPixel(px, static_cast<size_t>(opt.height) + ext - 1),
              "data bar stops at the data height");

        opt.guard_above = true;
        auto up = encoder::generate("5901234123457", opt);
        CHECK(up.height() == static_cast<size_t>(opt.height) + 2 * ext,
              "guard_above adds the same extension on top");
        CHECK(up.getPixel(quiet * unit, 0), "guard bar starts at the top row");
        CHECK(!up.getPixel(px, ext - 1) && up.getPixel(px, ext),
              "data bars start after the top extension");

        // Code 39 / 128 have no guards, so the extension must not apply to them.
        scl2::barcode::options plain;
        plain.standard = Standard::code39;
        plain.guard_above = true;
        CHECK(encoder::generate("HELLO", plain).height() == static_cast<size_t>(plain.height),
              "guard settings do not change a symbology without guards");
    }

    // ---- can_encode ----
    {
        CHECK(encoder::can_encode("HELLO-123", Standard::code39), "code39 accepts uppercase and digits");
        CHECK(!encoder::can_encode("hello", Standard::code39), "code39 rejects lowercase");
        CHECK(!encoder::can_encode("", Standard::code39), "code39 rejects empty");
        CHECK(encoder::can_encode("Hello, world!", Standard::code128), "code128 accepts printable ASCII");
        CHECK(encoder::can_encode(std::string("\x01\x7F"), Standard::code128), "code128 accepts control and DEL");
        CHECK(!encoder::can_encode(std::string("\x80"), Standard::code128), "code128 rejects above ASCII");
        CHECK(encoder::can_encode("5901234123457", Standard::ean13), "ean13 accepts 13 digits");
        CHECK(encoder::can_encode("590123412345", Standard::ean13), "ean13 accepts 12 digits without a check digit");
        CHECK(!encoder::can_encode("59012341234", Standard::ean13), "ean13 rejects 11 digits");
        CHECK(encoder::can_encode("036000291452", Standard::upca), "upca accepts 12 digits");
        CHECK(!encoder::can_encode("03600029145X", Standard::upca), "upca rejects non-digits");
        CHECK(!encoder::can_encode("590123412345", Standard::ean8), "ean8 rejects a 12-digit code");
        CHECK(encoder::can_encode("7351353", Standard::ean8), "ean8 accepts 7 digits");
        CHECK(!encoder::can_encode("735135", Standard::ean8), "ean8 rejects 6 digits");
    }
}

int main() {
#ifdef _MSC_VER
    // The Debug CRT shows a modal box for assert / STL checks and no catch
    // can see it, so route those reports to stderr instead.
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
    try {
        run_tests();
    } catch (const std::exception& e) {
        std::cerr << "Exception occured: " << e.what() << std::endl;
        return 1;
    } catch (...) {
        std::cerr << "Exception occured: unknown exception" << std::endl;
        return 1;
    }

    if (failed == 0) std::cout << "\nAll barcode tests passed." << std::endl;
    else std::cerr << "\n" << failed << " barcode test(s) failed." << std::endl;
    return failed == 0 ? 0 : 1;
}
