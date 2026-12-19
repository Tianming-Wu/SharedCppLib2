/*
    Digital Signature support for Windows platform.
*/

#pragma once


#include "bytearray.hpp"
#include <array>
#include <optional>
#include "platform.hpp"

namespace scl2 {

#ifdef OS_WINDOWS

class windigisign {
public:
    using publisher_key = std::array<unsigned char, 32>;
    // SHA-256 of the verified primary signer's DER SubjectPublicKeyInfo.
    // Returns no key for unsigned, untrusted or unreadable files.
    static std::optional<publisher_key> verified_publisher(const std::wstring& filepath);
    static bool validate_file(const std::wstring& filepath);
};

#endif


} // namespace scl2
