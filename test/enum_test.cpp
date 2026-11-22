/*
    Enum module tests for SharedCppLib2.
*/

#include <iostream>
#include <string>
#include <vector>
#include <cstdint>

#include <enum.hpp>

static int g_failed = 0;
static int g_total = 0;

static void check(const char* name, bool cond, const std::string& detail = "")
{
    ++g_total;
    if (cond) {
        std::cout << "[PASS] " << name << std::endl;
    } else {
        ++g_failed;
        std::cerr << "[FAIL] " << name;
        if (!detail.empty()) std::cerr << " -- " << detail;
        std::cerr << std::endl;
    }
}

#define EXPECT_TRUE(cond)  check(#cond, (cond))
#define EXPECT_FALSE(cond) check(#cond, !(cond))
#define EXPECT_EQ(a, b)    check(#a " == " #b, (a) == (b), std::to_string(a) + " != " + std::to_string(b))
#define EXPECT_STREQ(a, b) check(#a " == " #b, (a) == (b), std::string(a) + " != " + std::string(b))

// ============================================================
//  Test enums
// ============================================================

enum class Color {
    Red,
    Green,
    Blue,
    scl2_enum_size
};

scl2_strenum(Color, scl2::strenum_fallback_value,
    scl2_pair(Color::Red,   "Red"),
    scl2_pair(Color::Green, "Green"),
    scl2_pair(Color::Blue,  "Blue")
)


enum class Perm : uint32_t {
    Read  = 1 << 0,
    Write = 1 << 1,
    Exec  = 1 << 2,
    Admin = 1 << 3,
};

scl2_enum_bitop(Perm)
scl2_bitenum_traits(Perm, 0, 4)

scl2_bitstrenum(Perm, scl2::bitstrenum_fallback_value,
    scl2_pair(Perm::Read,  "Read"),
    scl2_pair(Perm::Write, "Write"),
    scl2_pair(Perm::Exec,  "Exec"),
    scl2_pair(Perm::Admin, "Admin")
)


// ============================================================
//  strenum tests
// ============================================================

void test_strenum_to_string_known()
{
    auto result = scl2::to_string(Color::Red);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Red");
}

void test_strenum_to_string_fallback_value()
{
    // Color::Blue is known, should work fine
    auto result = scl2::to_string(Color::Blue);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Blue");
}

void test_strenum_map_direct()
{
    const auto& m = get_strenum_map(Color::Red);
    auto result = m.to_string(Color::Green);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Green");
}

// ============================================================
//  strenum from_string tests
// ============================================================

void test_strenum_from_string_known()
{
    auto result = scl2::from_string<Color>("Red");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result.value() == Color::Red);
}

void test_strenum_from_string_another()
{
    auto result = scl2::from_string<Color>("Blue");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result.value() == Color::Blue);
}

void test_strenum_from_string_unknown()
{
    auto result = scl2::from_string<Color>("Purple");
    EXPECT_FALSE(result.has_value());
}

void test_strenum_from_string_empty()
{
    auto result = scl2::from_string<Color>("");
    EXPECT_FALSE(result.has_value());
}

void test_strenum_from_string_roundtrip()
{
    for (Color c : {Color::Red, Color::Green, Color::Blue}) {
        auto s = scl2::to_string(c);
        EXPECT_TRUE(s.has_value());
        auto back = scl2::from_string<Color>(s.value());
        EXPECT_TRUE(back.has_value());
        EXPECT_TRUE(back.value() == c);
    }
}

// ============================================================
//  bitstrenum tests
// ============================================================

void test_bitstrenum_single_flag()
{
    auto result = scl2::to_string(Perm::Read);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Read");
}

void test_bitstrenum_multi_flags()
{
    auto perm = Perm::Read | Perm::Write;
    auto result = scl2::to_string(perm);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Read | Write");
}

void test_bitstrenum_three_flags()
{
    auto perm = Perm::Read | Perm::Write | Perm::Exec;
    auto result = scl2::to_string(perm);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Read | Write | Exec");
}

void test_bitstrenum_all_flags()
{
    auto perm = Perm::Read | Perm::Write | Perm::Exec | Perm::Admin;
    auto result = scl2::to_string(perm);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Read | Write | Exec | Admin");
}

void test_bitstrenum_no_flag()
{
    // What happens with zero value?
    auto result = scl2::to_string(static_cast<Perm>(0));
    // With fallback_value, should return "0"
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "0");
}

void test_bitstrenum_map_direct()
{
    const auto& m = get_bitstrenum_map(Perm::Read);
    auto perm = Perm::Write | Perm::Admin;
    auto result = m.to_string(perm);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "Write | Admin");
}

// ============================================================
//  bitstrenum from_string tests
// ============================================================

void test_bitstrenum_from_string_single()
{
    auto result = scl2::from_string<Perm>("Read");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result.value() == Perm::Read);
}

void test_bitstrenum_from_string_multi()
{
    auto result = scl2::from_string<Perm>("Read | Write");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result.value() == (Perm::Read | Perm::Write));
}

void test_bitstrenum_from_string_three()
{
    auto result = scl2::from_string<Perm>("Read | Write | Exec");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result.value() == (Perm::Read | Perm::Write | Perm::Exec));
}

void test_bitstrenum_from_string_unknown()
{
    auto result = scl2::from_string<Perm>("Read | Unknown");
    EXPECT_FALSE(result.has_value());
}

void test_bitstrenum_from_string_empty()
{
    auto result = scl2::from_string<Perm>("");
    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result.value() == static_cast<Perm>(0));
}

void test_bitstrenum_from_string_roundtrip()
{
    auto perm = Perm::Read | Perm::Write | Perm::Admin;
    auto s = scl2::to_string(perm);
    EXPECT_TRUE(s.has_value());
    auto back = scl2::from_string<Perm>(s.value());
    EXPECT_TRUE(back.has_value());
    EXPECT_TRUE(back.value() == perm);
}

// ============================================================
//  bitenum_iterator tests
// ============================================================

void test_bitenum_iterator_single()
{
    auto perm = Perm::Read;
    std::vector<Perm> flags;
    for (auto f : scl2::bitenum_iterator(perm)) {
        flags.push_back(f);
    }
    EXPECT_EQ(flags.size(), (size_t)1);
    EXPECT_TRUE(flags[0] == Perm::Read);
}

void test_bitenum_iterator_multi()
{
    auto perm = Perm::Read | Perm::Write | Perm::Admin;
    std::vector<Perm> flags;
    for (auto f : scl2::bitenum_iterator(perm)) {
        flags.push_back(f);
    }
    EXPECT_EQ(flags.size(), (size_t)3);
}

void test_bitenum_iterator_none()
{
    auto perm = static_cast<Perm>(0);
    size_t count = 0;
    for (auto f : scl2::bitenum_iterator(perm)) {
        (void)f;
        ++count;
    }
    EXPECT_EQ(count, (size_t)0);
}

// ============================================================
//  bitstrenum fallback types
// ============================================================

// Define a second bitenum with partial flags to test fallback behavior
enum class PartialFlags : uint32_t {
    A = 1 << 0,
    B = 1 << 1,
    C = 1 << 2,
    D = 1 << 5,  // gap in bit positions
};

scl2_enum_bitop(PartialFlags)
scl2_bitenum_traits(PartialFlags, 0, 6)

void test_bitstrenum_fallback_partial()
{
    // Define with only A,B known; C,D unknown
    static const scl2::bitstrenum<PartialFlags> pf_map({
        scl2_pair(PartialFlags::A, "A"),
        scl2_pair(PartialFlags::B, "B"),
    }, scl2::bitstrenum_fallback_partial);

    auto val = PartialFlags::A | PartialFlags::C;
    auto result = pf_map.to_string(val);
    EXPECT_TRUE(result.has_value());
    // Should include known flag A but omit unknown C
    EXPECT_STREQ(result.value(), "A");
}

void test_bitstrenum_fallback_bitset()
{
    static const scl2::bitstrenum<PartialFlags> pf_map({
        scl2_pair(PartialFlags::A, "A"),
        scl2_pair(PartialFlags::B, "B"),
    }, scl2::bitstrenum_fallback_bitset);

    auto val = PartialFlags::A | PartialFlags::B;
    auto result = pf_map.to_string(val);
    EXPECT_TRUE(result.has_value());
    EXPECT_STREQ(result.value(), "A | B");
}

void test_bitstrenum_fallback_combined()
{
    static const scl2::bitstrenum<PartialFlags> pf_map({
        scl2_pair(PartialFlags::A, "A"),
        scl2_pair(PartialFlags::B, "B"),
    }, scl2::bitstrenum_fallback_combined);

    auto val = PartialFlags::A | PartialFlags::C;
    auto result = pf_map.to_string(val);
    EXPECT_TRUE(result.has_value());
    // Should contain A (known) and something for C (unknown bitset)
    EXPECT_TRUE(result.value().find("A") != std::string::npos);
    // The result should have a separator between known and unknown
    EXPECT_TRUE(result.value().find(" | ") != std::string::npos);
}

// ============================================================
//  main
// ============================================================

int main()
{
    std::cout << "=== strenum tests ===" << std::endl;
    test_strenum_to_string_known();
    test_strenum_to_string_fallback_value();
    test_strenum_map_direct();

    std::cout << "\n=== strenum from_string tests ===" << std::endl;
    test_strenum_from_string_known();
    test_strenum_from_string_another();
    test_strenum_from_string_unknown();
    test_strenum_from_string_empty();
    test_strenum_from_string_roundtrip();

    std::cout << "\n=== bitstrenum tests ===" << std::endl;
    test_bitstrenum_single_flag();
    test_bitstrenum_multi_flags();
    test_bitstrenum_three_flags();
    test_bitstrenum_all_flags();
    test_bitstrenum_no_flag();
    test_bitstrenum_map_direct();

    std::cout << "\n=== bitstrenum from_string tests ===" << std::endl;
    test_bitstrenum_from_string_single();
    test_bitstrenum_from_string_multi();
    test_bitstrenum_from_string_three();
    test_bitstrenum_from_string_unknown();
    test_bitstrenum_from_string_empty();
    test_bitstrenum_from_string_roundtrip();

    std::cout << "\n=== bitenum_iterator tests ===" << std::endl;
    test_bitenum_iterator_single();
    test_bitenum_iterator_multi();
    test_bitenum_iterator_none();

    std::cout << "\n=== bitstrenum fallback tests ===" << std::endl;
    test_bitstrenum_fallback_partial();
    test_bitstrenum_fallback_bitset();
    test_bitstrenum_fallback_combined();

    std::cout << "\n=== Results ===" << std::endl;
    std::cout << g_total << " tests, " << g_failed << " failed." << std::endl;
    return g_failed > 0 ? 1 : 0;
}
