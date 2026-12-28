#include <iostream>
#include <sstream>
#include <string>

#include <aes.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

namespace {
using scl2::bytearray;
using scl2::cipher_dir;

template<class Cipher>
bytearray stream_chunks(const bytearray& input, const bytearray& key, cipher_dir dir, size_t step) {
    typename Cipher::stream_type stream(key, dir);
    bytearray output;
    for (size_t pos = 0; pos < input.size(); pos += step) {
        output.append(stream.update(input.subarr(pos, step)));
        output.append(stream.update({}));
    }
    output.append(stream.end());
    return output;
}

template<class Cipher, class Error>
bool rejects_ciphertext(const bytearray& input, const bytearray& key) {
    typename Cipher::stream_type stream(key, cipher_dir::Decrypt);
    stream.update(input);
    try {
        stream.end();
        return false;
    } catch (const Error&) {
        return true;
    }
}

template<class Cipher>
void check_streams(const std::string& name, size_t iv_size) {
    bytearray key(Cipher::key_size + iv_size);
    for (size_t i = 0; i < key.size(); ++i) key.data()[i] = std::byte(i + 1);

    const bytearray short_text("test");
    const auto short_ct = Cipher::encrypt(short_text, key);
    typename Cipher::stream_type dec(key, cipher_dir::Decrypt);
    CHECK(dec.update(short_ct).empty(), name + " retains final block");
    CHECK(dec.end() == short_text, name + " strips padding at end");

    for (size_t len : {0, 1, 4, 15, 16, 17, 31, 32, 33, 79, 256, 4097}) {
        bytearray plain(len);
        for (size_t i = 0; i < len; ++i) plain.data()[i] = std::byte(i % 256);
        const auto ct = Cipher::encrypt(plain, key);
        for (size_t step : {1, 3, 15, 16, 17, 31, 32, 65, 8192}) {
            if (stream_chunks<Cipher>(plain, key, cipher_dir::Encrypt, step) != ct ||
                stream_chunks<Cipher>(ct, key, cipher_dir::Decrypt, step) != plain) {
                CHECK(false, name + " length=" + std::to_string(len) + " step=" + std::to_string(step));
                return;
            }
        }

        std::istringstream source(plain.toStdString());
        std::stringstream encrypted;
        std::ostringstream recovered;
        scl2::encrypt_stream<Cipher>(source, encrypted, key);
        scl2::decrypt_stream<Cipher>(encrypted, recovered, key);
        if (encrypted.str() != ct.toStdString() || recovered.str() != plain.toStdString()) {
            CHECK(false, name + " iostream length=" + std::to_string(len));
            return;
        }
    }
    CHECK(true, name + " arbitrary chunks and iostreams");

    const auto blocks = Cipher::encrypt(bytearray(32), key);
    for (size_t len : {0, 1, 15, 17, 31, 47}) {
        CHECK((rejects_ciphertext<Cipher, std::invalid_argument>(blocks.subarr(0, len), key)),
              name + " rejects ciphertext length " + std::to_string(len));
    }
    // Drop the genuine padding block, leaving a known invalid final plaintext block.
    for (int last : {0, 2, 17}) {
        bytearray invalid(32, std::byte{0});
        invalid.data()[31] = std::byte(last);
        auto bad_ct = Cipher::encrypt(invalid, key).subarr(0, 32);
        CHECK((rejects_ciphertext<Cipher, std::runtime_error>(bad_ct, key)),
              name + " rejects invalid padding ending in " + std::to_string(last));
    }
}
} // namespace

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

    check_streams<scl2::aes_ecb_128>("AES-128 ECB", 0);
    check_streams<scl2::aes_ecb_192>("AES-192 ECB", 0);
    check_streams<scl2::aes_ecb_256>("AES-256 ECB", 0);
    check_streams<scl2::aes_cbc_128>("AES-128 CBC", 16);
    check_streams<scl2::aes_cbc_192>("AES-192 CBC", 16);
    check_streams<scl2::aes_cbc_256>("AES-256 CBC", 16);
    return failed == 0 ? 0 : 1;
}
