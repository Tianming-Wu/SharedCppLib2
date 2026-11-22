#include <iostream>
#include <string>
#include <cstdio>

#include <xmath-reedsolomon.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

static scl2::bytearray make_bytes(const std::initializer_list<uint8_t>& vals) {
    scl2::bytearray ba(vals.size());
    size_t i = 0;
    for (uint8_t v : vals) ba[i++] = std::byte{v};
    return ba;
}

static std::string to_hex(const scl2::bytearray& ba) {
    std::string hex;
    for (size_t i = 0; i < ba.size(); ++i) {
        char buf[4];
        snprintf(buf, sizeof(buf), "%02x", static_cast<unsigned char>(ba[i]));
        hex += buf;
    }
    return hex;
}

int main() {
    // Golden vector verified against Project Nayuki's step-by-step demo:
    // "Hello, world! 123", version 1-M → 19 data codewords, 7 ECC codewords.
    {
        auto data = make_bytes({
            0x41,0x14,0x86,0x56,0xC6,0xC6,0xF2,0xC2,0x07,0x76,
            0xF7,0x26,0xC6,0x42,0x12,0x03,0x13,0x23,0x30
        });
        auto ecc = scl2::xmath::reedsolomon::encode(data, 7);
        CHECK(ecc.size() == 7, "ECC size == 7");
        CHECK(to_hex(ecc) == "85a95e070a36c9", "RS ECC matches Nayuki reference (85 A9 5E 07 0A 36 C9)");
    }

    // Determinism + edge cases
    {
        auto data = make_bytes({0x01, 0x02, 0x03});
        auto ecc  = scl2::xmath::reedsolomon::encode(data, 3);
        auto ecc2 = scl2::xmath::reedsolomon::encode(data, 3);
        CHECK(ecc.size() == 3, "ECC size == 3 for degree 3");
        CHECK(to_hex(ecc) == to_hex(ecc2), "RS is deterministic");

        scl2::bytearray empty;
        CHECK(scl2::xmath::reedsolomon::encode(empty, 0).size() == 0, "ec_count 0 returns empty");

        // All-zero data is valid and must produce a fixed result.
        auto z = make_bytes({0x00, 0x00, 0x00});
        auto ez = scl2::xmath::reedsolomon::encode(z, 4);
        CHECK(ez.size() == 4, "zero data ECC size == 4");
    }

    if (failed == 0) std::cout << "ALL PASS" << std::endl;
    else std::cout << failed << " FAILED" << std::endl;
    return failed;
}
