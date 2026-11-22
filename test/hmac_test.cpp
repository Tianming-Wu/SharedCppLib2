#include <iostream>
#include <string>
#include <vector>

#include <hmac.hpp>
#include <sha256.hpp>

struct TestCase {
    std::string name;
    scl2::bytearray key;
    scl2::bytearray message;
    std::string expected_lower_hex;
};

int main() {
    const std::vector<TestCase> test_cases = {
        {
            "rfc4231-case-1",
            scl2::bytearray(20, B(0x0b)),
            scl2::bytearray(std::string("Hi There")),
            "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"
        },
        {
            "rfc4231-case-2",
            scl2::bytearray(std::string("Jefe")),
            scl2::bytearray(std::string("what do ya want for nothing?")),
            "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"
        }
    };

    int failed = 0;
    for (const auto& test : test_cases)
    {
        const std::string actual = scl2::hmac<scl2::sha256>::compute(test.message, test.key).toHex();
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
