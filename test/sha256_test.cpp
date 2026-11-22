#include <iostream>
#include <string>
#include <vector>

#include <sha256.hpp>

struct TestCase {
    std::string name;
    scl2::bytearray message;
    std::string expected_lower_hex;
};

int main() {
    const std::vector<TestCase> test_cases = {
        {
            "empty",
            scl2::bytearray(),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
        },
        {
            "abc",
            scl2::bytearray(std::string("abc")),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
        },
        {
            "quick-brown-fox",
            scl2::bytearray(std::string("The quick brown fox jumps over the lazy dog")),
            "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592"
        },
        {
            "single-null-byte",
            scl2::bytearray{B(0x00)},
            "6e340b9cffb37a989ca544e6bb780a2c78901d3fb33738768511a30617afa01d"
        }
    };

    int failed = 0;
    for (const auto& test : test_cases)
    {
        const std::string actual = scl2::sha256::getMessageDigest(test.message).toHex();
        if (actual != test.expected_lower_hex)
        {
            ++failed;
            std::cerr
                << "[FAIL] " << test.name
                << "\n  expected: " << test.expected_lower_hex
                << "\n  actual:   " << actual
                << std::endl;
        }
        else
        {
            std::cout << "[PASS] " << test.name << std::endl;
        }
    }

    return failed == 0 ? 0 : 1;
}
