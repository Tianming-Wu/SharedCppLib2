#include <xstring.hpp>
#include <iostream>
#include <cassert>
#include <string>

#define TEST(name) std::cout << "  " << #name << "... "
#define PASS() std::cout << "PASS" << std::endl
#define FAIL(msg) std::cout << "FAIL: " << msg << std::endl; return 1

int main()
{
    std::cout << "=== xstring tests ===" << std::endl;

    // --- constructor & type ---
    std::cout << "[construct & type]" << std::endl;
    {
        scl2::xstring xs;
        TEST(null_type);        assert(xs.type() == scl2::xstring::stype::null); PASS();

        scl2::xstring a("hello");
        TEST(ansi_type);        assert(a.type() == scl2::xstring::stype::ansi); PASS();

        scl2::xstring w(L"hello");
        TEST(wchar_type);       assert(w.type() == scl2::xstring::stype::wchar); PASS();

        scl2::xstring u8(std::u8string(u8"hello"));
        TEST(u8_type);          assert(u8.type() == scl2::xstring::stype::u8char); PASS();
    }

    // --- empty / size ---
    std::cout << "[empty & size]" << std::endl;
    {
        scl2::xstring xs;
        TEST(null_empty);       assert(xs.empty()); PASS();
        TEST(null_size);        assert(xs.size() == 0); PASS();

        scl2::xstring a("abc");
        TEST(ansi_not_empty);   assert(!a.empty()); PASS();
        TEST(ansi_size);        assert(a.size() == 3); PASS();
    }

    // --- typed access (direct hit) ---
    std::cout << "[typed access - direct]" << std::endl;
    {
        scl2::xstring a("hello");
        TEST(a_direct);         assert(a.a() == "hello"); PASS();

        scl2::xstring w(L"world");
        TEST(w_direct);         assert(w.w() == L"world"); PASS();
    }

    // --- typed access (conversion) ---
    std::cout << "[typed access - conversion]" << std::endl;
    {
        scl2::xstring a("hello");
        TEST(a_to_w);           assert(a.w() == L"hello"); PASS();

        scl2::xstring w(L"world");
        TEST(w_to_a);           assert(w.a() == "world"); PASS();
    }

    // --- views ---
    std::cout << "[views]" << std::endl;
    {
        scl2::xstring a("hello");
        TEST(a_view_hit);       assert(a.a_view() == "hello"); PASS();
        TEST(w_view_miss);      assert(a.w_view().empty()); PASS();

        scl2::xstring xs;
        TEST(null_view);        assert(xs.a_view().empty()); PASS();
    }

    // --- conversion operators ---
    std::cout << "[conversion operators]" << std::endl;
    {
        scl2::xstring a("hello");
        std::string s = a;  // implicit operator scl2::string -> std::string
        TEST(implicit_str);     assert(s == "hello"); PASS();

        scl2::xstring w(L"world");
        std::wstring ws = w;
        TEST(implicit_wstr);    assert(ws == L"world"); PASS();

        scl2::string s2 = a;  // operator scl2::string
        TEST(op_scl2_str);      assert(s2 == "hello"); PASS();
    }

    // --- assignment (switch type) ---
    std::cout << "[assignment - switch type]" << std::endl;
    {
        scl2::xstring xs;
        xs = std::string("hello");
        TEST(ansi_assign);      assert(xs.type() == scl2::xstring::stype::ansi); PASS();
        TEST(ansi_value);       assert(xs.a() == "hello"); PASS();

        xs = std::wstring(L"world");
        TEST(wchar_assign);     assert(xs.type() == scl2::xstring::stype::wchar); PASS();
        TEST(wchar_value);      assert(xs.w() == L"world"); PASS();
    }

    // --- assign (keep type) ---
    std::cout << "[assign - keep type]" << std::endl;
    {
        scl2::xstring a("hello");
        scl2::xstring w(L"world");
        a.assign(w);
        TEST(assign_keep_ansi); assert(a.type() == scl2::xstring::stype::ansi); PASS();
        TEST(assign_value);     assert(a.a() == "world"); PASS();
    }

    // --- convert ---
    std::cout << "[convert]" << std::endl;
    {
        scl2::xstring xs("hello");
        xs.convert(scl2::xstring::stype::wchar);
        TEST(convert_type);     assert(xs.type() == scl2::xstring::stype::wchar); PASS();
        TEST(convert_value);    assert(xs.w() == L"hello"); PASS();

        xs.convert(scl2::xstring::stype::null);
        TEST(convert_null);     assert(xs.type() == scl2::xstring::stype::null); PASS();

        scl2::xstring a("test");
        scl2::xstring w = a.converted(scl2::xstring::stype::wchar);
        TEST(converted_orig);   assert(a.type() == scl2::xstring::stype::ansi); PASS();
        TEST(converted_new);    assert(w.type() == scl2::xstring::stype::wchar); PASS();
    }

    // --- clear / reset ---
    std::cout << "[clear & reset]" << std::endl;
    {
        scl2::xstring xs("hello");
        xs.clear();
        TEST(clear_empty);      assert(xs.empty()); PASS();
        TEST(clear_keep_type);  assert(xs.type() == scl2::xstring::stype::ansi); PASS();

        xs.reset();
        TEST(reset_null);       assert(xs.type() == scl2::xstring::stype::null); PASS();
    }

    // --- substr ---
    std::cout << "[substr]" << std::endl;
    {
        scl2::xstring a("hello world");
        TEST(substr_ansi);      assert(a.substr(0, 5).a() == "hello"); PASS();
        TEST(substr_pos);       assert(a.substr(6).a() == "world"); PASS();
    }

    // --- find / rfind / contains ---
    std::cout << "[find / rfind / contains]" << std::endl;
    {
        scl2::xstring a("hello world hello");
        TEST(find_hit);         assert(a.find(scl2::xstring("world")) == 6); PASS();
        TEST(find_miss);        assert(a.find(scl2::xstring("xyz")) == std::string::npos); PASS();
        TEST(rfind);            assert(a.rfind(scl2::xstring("hello")) == 12); PASS();
        TEST(contains_true);    assert(a.contains(scl2::xstring("world"))); PASS();
        TEST(contains_false);   assert(!a.contains(scl2::xstring("xyz"))); PASS();
    }

    // --- starts_with / ends_with ---
    std::cout << "[starts_with / ends_with]" << std::endl;
    {
        scl2::xstring a("hello world");
        TEST(starts_true);      assert(a.starts_with(scl2::xstring("hello"))); PASS();
        TEST(starts_false);     assert(!a.starts_with(scl2::xstring("world"))); PASS();
        TEST(ends_true);        assert(a.ends_with(scl2::xstring("world"))); PASS();
        TEST(ends_false);       assert(!a.ends_with(scl2::xstring("hello"))); PASS();
    }

    // --- cross-type comparison ---
    std::cout << "[cross-type comparison]" << std::endl;
    {
        scl2::xstring a("hello");
        scl2::xstring w(L"hello");
        TEST(cross_eq);         assert(a == w); PASS();
        TEST(cross_eq_rev);     assert(w == a); PASS();

        scl2::xstring a2("world");
        TEST(cross_neq);        assert(!(a == a2)); PASS();
    }

    // --- copy / move ---
    std::cout << "[copy & move]" << std::endl;
    {
        scl2::xstring a("hello");
        scl2::xstring b = a;  // copy
        TEST(copy_type);        assert(b.type() == a.type()); PASS();
        TEST(copy_value);       assert(b == a); PASS();

        scl2::xstring c = std::move(a);  // move
        TEST(move_value);       assert(c.a() == "hello"); PASS();
    }

    // --- cross-type find (wstring vs string) ---
    std::cout << "[cross-type find]" << std::endl;
    {
        scl2::xstring w(L"hello world");
        scl2::xstring key("world");
        TEST(cross_find);       assert(w.find(key) == 6); PASS();
    }

    std::cout << std::endl << "=== All xstring tests passed ===" << std::endl;
    return 0;
}
