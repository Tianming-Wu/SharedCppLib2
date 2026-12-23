#include <iostream>
#include <string>

#include <bytearray.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

static std::string hex(const scl2::bytearray& ba) {
    return ba.toHex();
}

// Build a bytearray from a hex string.
static scl2::bytearray hx(const std::string& s) {
    return scl2::bytearray::fromHex(s);
}

int main() {
    // ─── bitShiftLeft ────────────────────────────────────────────────
    {
        CHECK(hex(hx("0100").bitShiftLeft(8)) == "0000", "shiftL 0100 by 8 -> 0000");
        CHECK(hex(hx("4000").bitShiftLeft(1)) == "8000", "shiftL 4000 by 1 -> 8000");
        CHECK(hex(hx("010203").bitShiftLeft(8)) == "020300", "shiftL 010203 by 8 -> 020300");
        CHECK(hex(hx("8001").bitShiftLeft(1)) == "0002", "shiftL 8001 by 1 -> 0002");
        CHECK(hex(hx("0100").bitShiftLeft(9)) == "0000", "shiftL 0100 by 9 -> 0000");
        CHECK(hex(hx("0100").bitShiftLeft(0)) == "0100", "shiftL by 0 is identity");
        CHECK(hex(hx("010203").bitShiftLeft(17)) == "060000", "shiftL 010203 by 17 -> 060000 (beyond size)");
        CHECK(hex(hx("a1b2").bitShiftLeft(4)) == "1b20", "shiftL a1b2 by 4 -> 1b20");
    }

    // ─── bitShiftRight ───────────────────────────────────────────────
    {
        CHECK(hex(hx("0100").bitShiftRight(8)) == "0001", "shiftR 0100 by 8 -> 0001");
        CHECK(hex(hx("abcd").bitShiftRight(1)) == "55e6", "shiftR abcd by 1 -> 55e6");
        CHECK(hex(hx("010203").bitShiftRight(8)) == "000102", "shiftR 010203 by 8 -> 000102");
        CHECK(hex(hx("0080").bitShiftRight(1)) == "0040", "shiftR 0080 by 1 -> 0040");
        CHECK(hex(hx("0100").bitShiftRight(17)) == "0000", "shiftR 0100 by 17 -> 0000 (beyond size)");
        CHECK(hex(hx("a1b2").bitShiftRight(4)) == "0a1b", "shiftR a1b2 by 4 -> 0a1b");
    }

    // ─── bitRotateLeft ───────────────────────────────────────────────
    {
        CHECK(hex(hx("8000").bitRotateLeft(1)) == "0001", "rotL 8000 by 1 -> 0001");
        CHECK(hex(hx("0102").bitRotateLeft(8)) == "0201", "rotL 0102 by 8 -> 0201");
        CHECK(hex(hx("010203").bitRotateLeft(8)) == "020301", "rotL 010203 by 8 -> 020301");
        CHECK(hex(hx("010203").bitRotateLeft(16)) == "030102", "rotL 010203 by 16 -> 030102");
        CHECK(hex(hx("0100").bitRotateLeft(9)) == "0002", "rotL 0100 by 9 -> 0002");
        CHECK(hex(hx("010203").bitRotateLeft(40)) == "030102", "rotL 010203 by 40 == by 16");
        CHECK(hex(hx("010203").bitRotateLeft(24)) == "010203", "rotL 010203 by 24 (full cycle)");
        CHECK(hex(hx("010203").bitRotateLeft(0)) == "010203", "rotL by 0 is identity");
    }

    // ─── bitRotateRight ──────────────────────────────────────────────
    {
        CHECK(hex(hx("abcd").bitRotateRight(1)) == "d5e6", "rotR abcd by 1 -> d5e6");
        CHECK(hex(hx("0102").bitRotateRight(8)) == "0201", "rotR 0102 by 8 -> 0201");
        CHECK(hex(hx("010203").bitRotateRight(8)) == "030102", "rotR 010203 by 8 -> 030102");
        CHECK(hex(hx("010203").bitRotateRight(16)) == "020301", "rotR 010203 by 16 -> 020301");
        CHECK(hex(hx("0100").bitRotateRight(9)) == "8000", "rotR 0100 by 9 -> 8000");
        CHECK(hex(hx("010203").bitRotateRight(40)) == "020301", "rotR 010203 by 40 == by 16");
        CHECK(hex(hx("010203").bitRotateRight(24)) == "010203", "rotR 010203 by 24 (full cycle)");
    }

    // ─── bitTakeLeft ─────────────────────────────────────────────────
    {
        CHECK(hex(hx("abcd").bitTakeLeft(0)) == "", "takeL 0 bits -> empty");
        CHECK(hex(hx("abcd").bitTakeLeft(8)) == "ab", "takeL abcd by 8 -> ab");
        CHECK(hex(hx("abcd").bitTakeLeft(12)) == "abc0", "takeL abcd by 12 -> abc0 (left aligned)");
        CHECK(hex(hx("abcd").bitTakeLeft(16)) == "abcd", "takeL abcd by 16 -> abcd (all)");
        CHECK(hex(hx("abcd").bitTakeLeft(20)) == "abcd", "takeL abcd by 20 -> abcd (clamp)");
        CHECK(hex(hx("80").bitTakeLeft(1)) == "80", "takeL 80 by 1 -> 80");
        CHECK(hex(hx("ab").bitTakeLeft(4)) == "a0", "takeL ab by 4 -> a0");
        CHECK(hex(hx("ab").bitTakeLeft(7)) == "aa", "takeL ab by 7 -> aa");
    }

    // ─── bitTakeRight ────────────────────────────────────────────────
    {
        CHECK(hex(hx("abcd").bitTakeRight(0)) == "", "takeR 0 bits -> empty");
        CHECK(hex(hx("abcd").bitTakeRight(8)) == "cd", "takeR abcd by 8 -> cd");
        CHECK(hex(hx("abcd").bitTakeRight(12)) == "bcd0", "takeR abcd by 12 -> bcd0 (left aligned)");
        CHECK(hex(hx("abcd").bitTakeRight(16)) == "abcd", "takeR abcd by 16 -> abcd (all)");
        CHECK(hex(hx("abcd").bitTakeRight(20)) == "abcd", "takeR abcd by 20 -> abcd (clamp)");
        CHECK(hex(hx("01").bitTakeRight(1)) == "80", "takeR 01 by 1 -> 80 (left aligned)");
        CHECK(hex(hx("ab").bitTakeRight(4)) == "b0", "takeR ab by 4 -> b0 (left aligned)");
        CHECK(hex(hx("ab").bitTakeRight(7)) == "56", "takeR ab by 7 -> 56 (left aligned)");
        CHECK(hex(hx("010203").bitTakeRight(9)) == "0180", "takeR 010203 by 9 -> 0180 (left aligned)");
    }

    return failed == 0 ? 0 : 1;
}
