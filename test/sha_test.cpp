#include <sha1.hpp>
#include <sha512.hpp>
#include <iostream>

int main() {
    // SHA-1("abc") = a9993e364706816aba3e25717850c26c9cd0d89d
    std::string sha1_abc = scl2::sha1::getHexMessageDigest("abc");
    std::cout << "sha1(abc)   = " << sha1_abc << std::endl;
    bool sha1_ok = (sha1_abc == "A9993E364706816ABA3E25717850C26C9CD0D89D");

    // SHA-512("abc")
    std::string sha512_abc = scl2::sha512::getHexMessageDigest("abc");
    std::cout << "sha512(abc) = " << sha512_abc << std::endl;
    bool sha512_ok = (sha512_abc == "DDAF35A193617ABACC417349AE20413112E6FA4E89A97EA20A9EEEE64B55D39A2192992A274FC1A836BA3C23A3FEEBBD454D4423643CE80E2A9AC94FA54CA49F");

    // Empty string
    std::cout << "sha1(\"\")    = " << scl2::sha1::getHexMessageDigest("") << std::endl;
    std::cout << "sha512(\"\")  = " << scl2::sha512::getHexMessageDigest("") << std::endl;

    if (sha1_ok && sha512_ok) {
        std::cout << "ALL PASS" << std::endl;
        return 0;
    }
    std::cout << "FAILED" << std::endl;
    return 1;
}
