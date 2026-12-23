#include <iostream>
#include <string>

#include <aes.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

int main() {
    // ─── FIPS-197 AES-128 ECB (first block) ──────────────────────────
    {
        scl2::bytearray key({
            B(0x2b), B(0x7e), B(0x15), B(0x16),
            B(0x28), B(0xae), B(0xd2), B(0xa6),
            B(0xab), B(0xf7), B(0x15), B(0x88),
            B(0x09), B(0xcf), B(0x4f), B(0x3c)
        });
        scl2::bytearray pt({
            B(0x32), B(0x43), B(0xf6), B(0xa8),
            B(0x88), B(0x5a), B(0x30), B(0x8d),
            B(0x31), B(0x31), B(0x98), B(0xa2),
            B(0xe0), B(0x37), B(0x07), B(0x34)
        });
        auto ct = scl2::crypto::aes_ecb_128::encrypt(pt, key);
        CHECK(ct.subarr(0, 16).toHex() == "3925841d02dc09fbdc118597196a0b32",
              "FIPS-197 AES-128 ECB encrypt");
    }

    // ─── ECB round-trip: all key sizes ───────────────────────────────
    for (auto bits : {128, 192, 256}) {
        std::string msg = "ECB round-trip AES-" + std::to_string(bits);
        scl2::bytearray key(static_cast<size_t>(bits / 8), std::byte{0x2a});
        scl2::bytearray pt = scl2::bytearray(std::string("Multi-block message for ") + msg);

        scl2::bytearray ct, dec;
        if (bits == 128) { ct = scl2::crypto::aes_ecb_128::encrypt(pt, key); dec = scl2::crypto::aes_ecb_128::decrypt(ct, key); }
        if (bits == 192) { ct = scl2::crypto::aes_ecb_192::encrypt(pt, key); dec = scl2::crypto::aes_ecb_192::decrypt(ct, key); }
        if (bits == 256) { ct = scl2::crypto::aes_ecb_256::encrypt(pt, key); dec = scl2::crypto::aes_ecb_256::decrypt(ct, key); }
        CHECK(dec.toStdString() == pt.toStdString(), msg);
    }

    // ─── CBC round-trip: all key sizes ───────────────────────────────
    for (auto bits : {128, 192, 256}) {
        std::string msg = "CBC round-trip AES-" + std::to_string(bits);
        scl2::bytearray keyiv(static_cast<size_t>(bits / 8 + 16), std::byte{0x1b});
        scl2::bytearray pt = scl2::bytearray(std::string("CBC chained message ") + msg);

        scl2::bytearray ct, dec;
        if (bits == 128) { ct = scl2::crypto::aes_cbc_128::encrypt(pt, keyiv); dec = scl2::crypto::aes_cbc_128::decrypt(ct, keyiv); }
        if (bits == 192) { ct = scl2::crypto::aes_cbc_192::encrypt(pt, keyiv); dec = scl2::crypto::aes_cbc_192::decrypt(ct, keyiv); }
        if (bits == 256) { ct = scl2::crypto::aes_cbc_256::encrypt(pt, keyiv); dec = scl2::crypto::aes_cbc_256::decrypt(ct, keyiv); }
        CHECK(dec.toStdString() == pt.toStdString(), msg);
    }

    // ─── Instance API ────────────────────────────────────────────────
    {
        scl2::bytearray key(static_cast<size_t>(16), std::byte{0});
        scl2::bytearray pt = scl2::bytearray("Instance API test message!");
        scl2::crypto::aes_ecb_128 aes(key);
        auto ct = aes.encrypt(pt);
        auto dec = aes.decrypt(ct);
        CHECK(dec.toStdString() == pt.toStdString(), "AES-128 ECB instance API");
    }

    // ─── CBC instance API ────────────────────────────────────────────
    {
        scl2::bytearray keyiv(static_cast<size_t>(32), std::byte{0});
        scl2::bytearray pt = scl2::bytearray("CBC instance API works!");
        scl2::crypto::aes_cbc_128 aes(keyiv);
        auto ct = aes.encrypt(pt);
        auto dec = aes.decrypt(ct);
        CHECK(dec.toStdString() == pt.toStdString(), "AES-128 CBC instance API");
    }

    // ─── Empty plaintext ─────────────────────────────────────────────
    {
        auto ct = scl2::crypto::aes_ecb_128::encrypt(scl2::bytearray(), scl2::bytearray(static_cast<size_t>(16), std::byte{0}));
        auto dec = scl2::crypto::aes_ecb_128::decrypt(ct, scl2::bytearray(static_cast<size_t>(16), std::byte{0}));
        CHECK(dec.empty(), "Empty plaintext");
    }

    // ─── Wrong key size ──────────────────────────────────────────────
    {
        bool threw = false;
        try { scl2::crypto::aes_ecb_128::encrypt(scl2::bytearray(static_cast<size_t>(16), std::byte{0}), scl2::bytearray(static_cast<size_t>(8), std::byte{0})); }
        catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw, "Wrong key size check");
    }

    return failed == 0 ? 0 : 1;
}
