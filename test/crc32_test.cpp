#include <iostream>
#include <string>

#include <crc32.hpp>
#include <hash_api.hpp>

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

int main() {
    // Known CRC32 test vectors
    // "abc"       → 0x352441C2
    // ""          → 0x00000000
    // "123456789" → 0xCBF43926 (standard check value)

    {
        scl2::bytearray data = scl2::bytearray("abc");
        auto result = scl2::crc32::hash(data);
        CHECK(result.size() == 4, "CRC32 result size = 4");
        CHECK(to_hex(result) == "352441c2", "CRC32('abc') = 352441C2");
    }

    {
        scl2::bytearray data;
        auto result = scl2::crc32::hash(data);
        CHECK(to_hex(result) == "00000000", "CRC32('') = 00000000");
    }

    {
        scl2::bytearray data = scl2::bytearray("123456789");
        auto result = scl2::crc32::hash(data);
        CHECK(to_hex(result) == "cbf43926", "CRC32('123456789') = CBF43926");
    }

    // Streaming API
    {
        scl2::crc32::stream_type hasher;
        hasher.update(scl2::bytearray("ab"));
        hasher.update(scl2::bytearray("c"));
        auto result = hasher.end();
        CHECK(to_hex(result) == "352441c2", "Streaming CRC32('ab'+'c') = 352441C2");
    }

    // Verify concept conformance
    scl2_check_hashing_support(scl2::crc32);

    return failed == 0 ? 0 : 1;
}
