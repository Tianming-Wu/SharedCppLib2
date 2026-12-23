/*
    encoding: the encoding boundary.

    What is checked here is bytes, not whether it compiles:
      - strip_bom: the UTF-8 mark, the wide U+FEFF, no mark, only a mark, a mark in the middle
      - path_to_utf8: a CJK path, and that the text goes back into a path
      - is_valid_utf8: valid, truncated, overlong, surrogate, out of range, stray continuation
      - from_codepage / to_codepage: a 936 round trip, invalid input, text that does not fit,
        a code page the system does not know
      - enable_utf8_console: the console is in CP_UTF8, and restore puts it back
      - str_to_wstr / wstr_to_str: invalid UTF-8 becomes U+FFFD instead of being cut
*/

#include <encoding.hpp>
#include <platform.hpp>
#include <string.hpp>

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

// u8path() is deprecated in C++20; from there the path constructor takes the UTF-8 form itself.
static fs::path path_from_utf8(const std::string& text)
{
#if defined(__cpp_lib_char8_t)
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
#else
    return fs::u8path(text);
#endif
}

int main()
{
    int failed = 0;
    int checks = 0;

    auto check = [&](bool ok, const std::string& what) {
        ++checks;
        if (!ok) {
            ++failed;
            std::cerr << "[FAIL] " << what << "\n";
        }
    };

    // --- is_valid_utf8 ---
    check(scl2::is_valid_utf8(""), "is_valid_utf8: empty is valid");
    check(scl2::is_valid_utf8("\xE4\xBD\xA0\xE5\xA5\xBD"), "is_valid_utf8: CJK is valid");
    check(!scl2::is_valid_utf8("\x80"), "is_valid_utf8: a stray continuation byte is not");
    check(!scl2::is_valid_utf8("\xE4\xBD"), "is_valid_utf8: a truncated sequence is not");
    check(!scl2::is_valid_utf8("\xC0\xAF"), "is_valid_utf8: an overlong form is not");
    check(!scl2::is_valid_utf8("\xED\xA0\x80"), "is_valid_utf8: a surrogate half is not");
    check(!scl2::is_valid_utf8("\xF5\x80\x80\x80"), "is_valid_utf8: above U+10FFFF is not");
    check(scl2::is_valid_utf8("\xF4\x8F\xBF\xBF"), "is_valid_utf8: U+10FFFF itself is valid");

    // --- strip_bom ---
    const std::string bom("\xEF\xBB\xBF", 3);
    check(scl2::strip_bom(bom + "abc") == "abc", "strip_bom: the utf-8 mark is removed");
    check(scl2::strip_bom(std::string("abc")) == "abc", "strip_bom: text without one is untouched");
    check(scl2::strip_bom(bom).empty(), "strip_bom: a mark on its own leaves nothing");
    check(scl2::strip_bom("a" + bom + "b") == "a" + bom + "b", "strip_bom: one in the middle stays");
    check(scl2::strip_bom(std::wstring(L"\uFEFFabc")) == L"abc", "strip_bom: a wide U+FEFF is removed");

    scl2::string wrapped = bom + "abc";
    wrapped = scl2::strip_bom(std::move(wrapped));
    check(wrapped == "abc", "strip_bom: the scl2::string overload");

    // --- path_to_utf8 ---
    const fs::path cjk_file = fs::path(u8"\u4E2D\u6587\u76EE\u5F55") / u8"\u6587\u4EF6.txt";
    check(scl2::path_to_utf8(cjk_file.filename()) == "\xE6\x96\x87\xE4\xBB\xB6.txt",
          "path_to_utf8: the filename bytes are UTF-8");
    check(scl2::is_valid_utf8(scl2::path_to_utf8(cjk_file)),
          "path_to_utf8: the whole path is valid UTF-8");
    check(path_from_utf8(scl2::path_to_utf8(cjk_file)) == cjk_file,
          "path_to_utf8: the text goes back into a path");

    std::error_code ec;
    const fs::path probe_dir = fs::temp_directory_path() / u8"scl2_encoding_test_\u4E2D\u6587";
    fs::remove_all(probe_dir, ec);
    fs::create_directories(probe_dir, ec);
    check(fs::is_directory(probe_dir, ec),
          "path_to_utf8: a directory with a CJK name can be created");
    fs::remove_all(probe_dir, ec);
    check(!fs::exists(probe_dir, ec), "path_to_utf8: the test directory is gone again");

    // --- from_codepage / to_codepage ---
    // "你好" is E4 BD A0 E5 A5 BD in UTF-8 and C4 E3 BA C3 in GBK (936).
    const std::string nihao_utf8 = "\xE4\xBD\xA0\xE5\xA5\xBD";
#ifdef _WIN32
    const std::string nihao_gbk = "\xC4\xE3\xBA\xC3";

    check(scl2::to_codepage(936, nihao_utf8) == nihao_gbk, "to_codepage(936): the GBK bytes");
    check(scl2::from_codepage(936, nihao_gbk) == nihao_utf8, "from_codepage(936): back to UTF-8");
    check(scl2::from_codepage(65001, nihao_utf8) == nihao_utf8,
          "from_codepage(65001): utf-8 passes through");
    check(scl2::from_codepage(65001, std::string("\x80")) == "\xEF\xBF\xBD",
          "from_codepage(65001): an invalid byte becomes U+FFFD");
    check(scl2::to_codepage(20127, nihao_utf8) == "??",
          "to_codepage(20127): what ascii cannot hold becomes '?'");
    check(scl2::from_codepage(936, "").empty() && scl2::to_codepage(936, "").empty(),
          "code page conversions: empty stays empty");

    bool threw = false;
    try { (void)scl2::from_codepage(99999, "x"); }
    catch (const std::runtime_error&) { threw = true; }
    check(threw, "from_codepage: an unknown code page throws");

#else
    check(scl2::from_codepage(936, nihao_utf8) == nihao_utf8 &&
          scl2::to_codepage(936, nihao_utf8) == nihao_utf8,
          "non-Windows code page conversions preserve UTF-8 bytes");
#endif
    check(scl2::from_ansi(scl2::to_ansi("plain ascii")) == "plain ascii",
          "from_ansi / to_ansi: ascii round trip");

#ifdef _WIN32
    // --- console code page ---
    const auto before = platform::windows::enable_utf8_console();
    check(GetConsoleOutputCP() == CP_UTF8 || GetConsoleOutputCP() == 0,
          "enable_utf8_console: the output code page is UTF-8 (0 means no console)");
    check(GetConsoleCP() == CP_UTF8 || GetConsoleCP() == 0,
          "enable_utf8_console: the input code page is UTF-8 (0 means no console)");
    platform::windows::restore_console_code_pages(before);
    check(GetConsoleOutputCP() == before.output,
          "restore_console_code_pages: the output code page is back");
    check(GetConsoleCP() == before.input, "restore_console_code_pages: the input code page is back");

#endif
    // --- U+FFFD on the library's own conversion (string module) ---
    const std::wstring mixed = scl2::str_to_wstr(std::string("\xE4\xBD\xA0\x80\xE5\xA5\xBD"));
    check(mixed == std::wstring(L"\u4F60\uFFFD\u597D"),
          "str_to_wstr: the bad byte becomes U+FFFD and its neighbours survive");
    check(scl2::wstr_to_str(mixed) == std::string("\xE4\xBD\xA0\xEF\xBF\xBD\xE5\xA5\xBD"),
          "wstr_to_str: U+FFFD comes back as EF BF BD");

    if (failed == 0)
        std::cout << "encoding: " << checks << " checks passed\n";
    else
        std::cerr << "encoding: " << failed << " of " << checks << " checks failed\n";

    return failed == 0 ? 0 : 1;
}
