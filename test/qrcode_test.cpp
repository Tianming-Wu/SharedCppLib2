#include <iostream>
#include <string>
#include <cstdio>

#include <qrcode.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

static std::string to_hex(const scl2::bytearray& ba) {
    std::string hex;
    for (size_t i = 0; i < ba.size(); ++i) {
        char buf[4];
        snprintf(buf, sizeof(buf), "%02x", static_cast<unsigned char>(ba[i]));
        hex += buf;
    }
    return hex;
}

// Compile-time verification of the constexpr patterns.
static_assert(scl2::qrcode::sizeForVersion(scl2::qrcode::Version::v1) == 21, "v1 = 21 modules");
static_assert(scl2::qrcode::sizeForVersion(scl2::qrcode::Version::v40) == 177, "v40 = 177 modules");
static_assert(scl2::qrcode::finder_pattern_7.get(0, 0) == true,  "finder corner dark");
static_assert(scl2::qrcode::finder_pattern_7.get(3, 3) == true,  "finder center dark");
static_assert(scl2::qrcode::finder_pattern_7.get(3, 0) == true,  "finder outer top dark");
static_assert(scl2::qrcode::finder_pattern_7.get(3, 1) == false, "finder inner ring white");
static_assert(scl2::qrcode::finder_pattern_7.get(2, 3) == true,  "finder center 3x3 (left) dark");
static_assert(scl2::qrcode::finder_pattern_7.get(4, 4) == true,  "finder center 3x3 (bottom-right) dark");
static_assert(scl2::qrcode::finder_pattern_7.get(1, 3) == false, "outside center 3x3 is white");
static_assert(scl2::qrcode::alignment_pattern_5.get(2, 2) == true, "alignment center dark");
static_assert(scl2::qrcode::alignment_pattern_5.get(0, 0) == true, "alignment corner dark");
static_assert(scl2::qrcode::alignment_pattern_5.get(1, 1) == false, "alignment inner ring white");

int main() {
    CHECK(scl2::qrcode::sizeForVersion(scl2::qrcode::Version::v1) == 21, "sizeForVersion(v1) == 21");
    CHECK(scl2::qrcode::sizeForVersion(scl2::qrcode::Version::v40) == 177, "sizeForVersion(v40) == 177");

    // ---- make_matrix: function patterns ----
    {
        scl2::qrcode::encoder::options opt;
        opt.version = scl2::qrcode::Version::v1;
        auto m = scl2::qrcode::encoder::make_matrix("hello", opt);
        CHECK(m.width() == 21 && m.height() == 21, "v1 matrix is 21x21");

        // top-left finder
        CHECK(m.getPixel(0, 0) == true, "TL finder corner dark");
        CHECK(m.getPixel(3, 3) == true, "TL finder center dark");
        CHECK(m.getPixel(3, 1) == false, "TL finder inner ring white");
        // top-right finder
        CHECK(m.getPixel(20, 0) == true, "TR finder corner dark");
        CHECK(m.getPixel(20, 3) == true, "TR finder center dark");
        // bottom-left finder
        CHECK(m.getPixel(0, 20) == true, "BL finder corner dark");
        CHECK(m.getPixel(3, 20) == true, "BL finder center dark");
        // separators stay white
        CHECK(m.getPixel(7, 3) == false, "TL right separator white");
        CHECK(m.getPixel(3, 7) == false, "TL bottom separator white");
        // timing pattern (row/col 6, alternating from dark)
        CHECK(m.getPixel(8, 6) == true,  "timing dark at 8");
        CHECK(m.getPixel(9, 6) == false, "timing light at 9");
        CHECK(m.getPixel(6, 8) == true,  "timing dark at 8 (column)");
        // dark module at (8, n-8) = (8, 13)
        CHECK(m.getPixel(8, 13) == true, "dark module");
    }

    // ---- generate: quiet zone ----
    {
        scl2::qrcode::encoder::options opt;
        opt.version = scl2::qrcode::Version::v1;
        opt.quiet_zone = 4;
        auto img = scl2::qrcode::encoder::generate("hello", opt);
        CHECK(img.width() == 21 + 8 && img.height() == 21 + 8, "generate adds quiet zone (21+8)");
        CHECK(img.getPixel(0, 0) == false, "quiet zone corner white");
        CHECK(img.getPixel(4 + 0, 4 + 0) == true, "matrix content inside quiet zone");
        CHECK(img.getPixel(4 + 3, 4 + 3) == true, "finder center inside quiet zone");
    }

    // ---- detect_mode ----
    {
        CHECK(scl2::qrcode::detect_mode("1234567890") == scl2::qrcode::Mode::numeric, "digits -> numeric");
        CHECK(scl2::qrcode::detect_mode("HELLO 123") == scl2::qrcode::Mode::alphanumeric, "uppercase -> alphanumeric");
        CHECK(scl2::qrcode::detect_mode("$%*+-./:") == scl2::qrcode::Mode::alphanumeric, "alnum symbols -> alphanumeric");
        CHECK(scl2::qrcode::detect_mode("Hello") == scl2::qrcode::Mode::byte, "lowercase -> byte");
        CHECK(scl2::qrcode::detect_mode("https://example.com") == scl2::qrcode::Mode::byte, "URL -> byte");
        CHECK(scl2::qrcode::detect_mode("123a") == scl2::qrcode::Mode::byte, "one bad char drops numeric -> byte");
    }

    // ---- encode_data + build_codewords: Nayuki golden vector ----
    // "Hello, world! 123" in byte mode, version 1-L (19 data codewords, 7 ECC).
    {
        auto data = scl2::qrcode::encoder::encode_data(
            "Hello, world! 123", scl2::qrcode::Mode::byte,
            scl2::qrcode::ErrorCorrectionLevel::L, scl2::qrcode::Version::v1);
        CHECK(data.size() == 19, "v1-L byte mode -> 19 data codewords");
        CHECK(to_hex(data) == "41148656c6c6f2c20776f726c6421203132330",
              "data codewords match Nayuki reference");

        auto cw = scl2::qrcode::encoder::build_codewords(data,
            scl2::qrcode::Version::v1, scl2::qrcode::ErrorCorrectionLevel::L);
        CHECK(cw.size() == 26, "v1-L total codewords = 19 data + 7 ECC = 26");
        CHECK(to_hex(cw) == "41148656c6c6f2c20776f726c642120313233085a95e070a36c9",
              "interleaved codewords match Nayuki reference");
    }

    // ---- select_version ----
    {
        using scl2::qrcode::Mode;
        using scl2::qrcode::ErrorCorrectionLevel;
        CHECK(scl2::qrcode::encoder::select_version("hello", Mode::byte, ErrorCorrectionLevel::L) == scl2::qrcode::Version::v1,
              "5 chars -> v1");
        CHECK(scl2::qrcode::encoder::select_version("12345678901234567890123456789012", Mode::numeric, ErrorCorrectionLevel::M) == scl2::qrcode::Version::v1,
              "32 digits numeric v1-M (fits 16 bytes)");
    }

    // ---- make_matrix: full encode (data + mask + format info) ----
    {
        scl2::qrcode::encoder::options opt;
        opt.version = scl2::qrcode::Version::v1;
        opt.mask = 0; // force mask 0 so format bits are predictable
        auto m = scl2::qrcode::encoder::make_matrix("Hello, world!", opt);
        CHECK(m.width() == 21 && m.height() == 21, "v1 full matrix is 21x21");

        // finder center 3x3 is now correctly drawn
        CHECK(m.getPixel(2, 3) == true, "finder center 3x3 (2,3) dark");
        CHECK(m.getPixel(4, 4) == true, "finder center 3x3 (4,4) dark");
        CHECK(m.getPixel(1, 3) == false, "outside center 3x3 white");

        // format info: ECC=M (00) + mask 0 -> bits = 0x5412
        CHECK(m.getPixel(8, 0) == false, "format bit0 == 0");
        CHECK(m.getPixel(8, 1) == true,  "format bit1 == 1");
        CHECK(m.getPixel(8, 4) == true,  "format bit4 == 1");
        CHECK(m.getPixel(5, 8) == false, "format bit9 == 0");
        CHECK(m.getPixel(4, 8) == true,  "format bit10 == 1");
        CHECK(m.getPixel(0, 8) == true,  "format bit14 == 1");
        // copy 2 (n = 21)
        CHECK(m.getPixel(20, 8) == false, "format copy2 bit0 == 0");
        CHECK(m.getPixel(19, 8) == true,  "format copy2 bit1 == 1");
        CHECK(m.getPixel(8, 16) == true,  "format copy2 bit10 == 1");
    }

    // mask selection is deterministic
    {
        scl2::qrcode::encoder::options opt;
        opt.version = scl2::qrcode::Version::v1;
        auto a = scl2::qrcode::encoder::make_matrix("Hello, world!", opt);
        auto b = scl2::qrcode::encoder::make_matrix("Hello, world!", opt);
        bool same = true;
        for (size_t y = 0; y < a.height() && same; ++y)
            for (size_t x = 0; x < a.width() && same; ++x)
                if (a.getPixel(x, y) != b.getPixel(x, y)) same = false;
        CHECK(same, "make_matrix is deterministic");
    }

    // ---- alignment patterns (v >= 2) ----
    {
        scl2::qrcode::encoder::options opt;
        opt.version = scl2::qrcode::Version::v2;
        auto m = scl2::qrcode::encoder::make_matrix("Hello, world!", opt);
        CHECK(m.width() == 25, "v2 matrix is 25x25");
        // v2 has a single alignment pattern centered at (18, 18)
        CHECK(m.getPixel(18, 18) == true,  "v2 alignment center dark");
        CHECK(m.getPixel(18, 17) == false, "v2 alignment ring white");
        CHECK(m.getPixel(16, 16) == true,  "v2 alignment corner dark");
    }

    // ---- version info (v >= 7) ----
    {
        scl2::qrcode::encoder::options opt;
        opt.version = scl2::qrcode::Version::v7;
        auto m = scl2::qrcode::encoder::make_matrix("Hello, world!", opt);
        CHECK(m.width() == 45, "v7 matrix is 45x45");
        // v7 version info = 0x7C94, placed at (n-11..n-9, 0..5) and transposed
        CHECK(m.getPixel(34, 0) == false, "v7 version bit0 == 0");
        CHECK(m.getPixel(35, 0) == false, "v7 version bit1 == 0");
        CHECK(m.getPixel(36, 0) == true,  "v7 version bit2 == 1");
        CHECK(m.getPixel(34, 1) == false, "v7 version bit3 == 0");
        CHECK(m.getPixel(35, 1) == true,  "v7 version bit4 == 1");
        CHECK(m.getPixel(0, 34) == false, "v7 version copy2 bit0 == 0");
        CHECK(m.getPixel(0, 35) == false, "v7 version copy2 bit1 == 0");
        CHECK(m.getPixel(1, 34) == false, "v7 version copy2 bit3 == 0");
    }

    if (failed == 0) std::cout << "ALL PASS" << std::endl;
    else std::cout << failed << " FAILED" << std::endl;
    return failed;
}
