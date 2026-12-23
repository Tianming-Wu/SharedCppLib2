#include <iostream>

#include <color.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

// Compile-time verification: color conversions must be usable in constant
// expressions (they are defined inline in color.hpp, not in a .cpp).
static_assert(scl2::colors::white.is_rgb(), "colors::white is RGB (constexpr)");
static_assert(scl2::colors::white == scl2::color(255, 255, 255), "colors::white == rgb(255,255,255) (constexpr)");
static_assert(scl2::color(255, 0, 0) == scl2::color(scl2::builtin_color::Red).to_rgb(), "builtin Red -> RGB (constexpr)");
static_assert(scl2::colors::blue.to_cmyk().is_cmyk(), "colors::blue -> CMYK (constexpr)");
static_assert(scl2::color(scl2::builtin_color::Black).to_rgb() == scl2::colors::black, "builtin Black round-trip (constexpr)");

// blend / operator+ / rgba8 must be constexpr too.
static_assert(scl2::blend(scl2::color(255, 255, 255), scl2::color(0, 0, 0), 0) == scl2::color(255, 255, 255, 255), "blend t=0 keeps a (constexpr)");
static_assert(scl2::blend(scl2::color(255, 255, 255), scl2::color(0, 0, 0), 255) == scl2::color(0, 0, 0, 255), "blend t=255 keeps b (constexpr)");
static_assert(scl2::color(0, 0, 0, 0).blend(scl2::color(255, 255, 255, 255)) == scl2::color(128, 128, 128, 128), "color::blend 50/50 (constexpr)");
static_assert(scl2::color(255, 0, 0) + scl2::color(0, 255, 0) == scl2::color(127, 128, 0), "color::operator+ (constexpr)");
static_assert(sizeof(scl2::rgba8) == 4, "rgba8 is exactly 4 bytes (constexpr)");
static_assert(scl2::rgba8(1, 2, 3, 4) == scl2::rgba8(scl2::color::rgba(1, 2, 3, 4)), "rgba8 from color (constexpr)");
static_assert(scl2::rgba8(10, 20, 30, 40).to_color() == scl2::color(10, 20, 30, 40), "rgba8 to color (constexpr)");
static_assert(scl2::rgba8(0, 0, 0, 0) + scl2::rgba8(255, 255, 255, 255) == scl2::rgba8(128, 128, 128, 128), "rgba8::operator+ (constexpr)");

int main() {
    CHECK(scl2::colors::white == scl2::color(255, 255, 255), "colors::white == rgb(255,255,255)");
    CHECK(scl2::colors::red == scl2::color(255, 0, 0), "colors::red == rgb(255,0,0)");
    CHECK(scl2::colors::blue.is_rgb(), "colors::blue is RGB");
    CHECK(scl2::colors::null.is_null(), "colors::null is null");

    auto orange_cmyk = scl2::colors::orange.to_cmyk();
    CHECK(orange_cmyk.is_cmyk(), "colors::orange.to_cmyk() is CMYK");

    // CMYK -> RGB round-trip: allow a small rounding tolerance, since the
    // channel scaling (255 * (1 - x/255)) can round either way by 1.
    auto back_rgb = orange_cmyk.to_rgb();
    int dr = std::abs(static_cast<int>(back_rgb.v1) - 255);
    int dg = std::abs(static_cast<int>(back_rgb.v2) - 165);
    int db = std::abs(static_cast<int>(back_rgb.v3) - 0);
    CHECK(dr <= 1 && dg <= 1 && db <= 1, "orange CMYK round-trip within tolerance");

    // RGBA conversion keeps alpha
    auto rgba = scl2::color(10, 20, 30, 200).to_rgba();
    CHECK(rgba.is_rgba() && rgba.v4 == 200, "RGBA preserves alpha");

    // color blend / operator+
    auto mixed = scl2::color(255, 0, 0) + scl2::color(0, 255, 0);
    CHECK(mixed.is_rgba() && mixed.v1 == 127 && mixed.v2 == 128 && mixed.v3 == 0, "color operator+ gives 50/50 RGBA blend");
    auto weighted = scl2::blend(scl2::color(0, 0, 0), scl2::color(255, 255, 255), 64);
    CHECK(weighted.v1 == 64 && weighted.v2 == 64 && weighted.v3 == 64, "free blend with t=64");

    // rgba8 round-trips through color
    scl2::rgba8 px(scl2::color(12, 34, 56, 78));
    CHECK(px.r == 12 && px.g == 34 && px.b == 56 && px.a == 78, "rgba8 from color copies RGBA channels");
    scl2::color back = px.to_color();
    CHECK(back.is_rgba() && back.v1 == 12 && back.v2 == 34 && back.v3 == 56 && back.v4 == 78, "rgba8 to color keeps RGBA channels");

    if (failed == 0) std::cout << "ALL PASS" << std::endl;
    else std::cout << failed << " FAILED" << std::endl;
    return failed;
}
