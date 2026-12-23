#include <stringlist.hpp>
#include <iostream>
#include <cassert>
#include <string>

#define TEST(name) std::cout << "[TEST] " << name << " ... "

int main() {
    using scl2::stringlist;
    int passed = 0, failed = 0;

    // split (char delimiter)
    TEST("split(char delim)");
    {
        auto sl = stringlist::split("a,b,c", ',');
        assert(sl.size() == 3);
        assert(sl[0] == "a" && sl[1] == "b" && sl[2] == "c");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // split (string delimiter)
    TEST("split(string delim)");
    {
        auto sl = stringlist::split("hello::world::!", "::");
        assert(sl.size() == 3);
        assert(sl[0] == "hello" && sl[1] == "world" && sl[2] == "!");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // split (stringlist delimiters)
    TEST("split(stringlist delims)");
    {
        auto sl = stringlist::split("a,b;c:d", stringlist{",", ";", ":"});
        assert(sl.size() == 4);
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // join
    TEST("join");
    {
        stringlist sl = {"apple", "banana", "cherry"};
        auto joined = sl.join(", ");
        assert(joined == "apple, banana, cherry");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // xsplit: delimiter ',' but not inside [ ]
    TEST("xsplit (binding pairs)");
    {
        auto sl = stringlist::xsplit("a,[b,c],d", ",", "[", "]", true);
        assert(sl.size() == 3);
        assert(sl[0] == "a");
        assert(sl[1] == "b,c");    // brackets removed
        assert(sl[2] == "d");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // xsplit: keep binding chars
    TEST("xsplit (keep bindings)");
    {
        auto sl = stringlist::xsplit("x,(y,z),w", ",", "(", ")", false);
        assert(sl.size() == 3);
        assert(sl[0] == "x");
        assert(sl[1] == "(y,z)");
        assert(sl[2] == "w");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // exsplit: same-char open/close pair (e.g. "..." quoting)
    TEST("exsplit (same-char quotes)");
    {
        auto sl = stringlist::exsplit("hello,\"world, cpp\",end", ",", "\"", "\"", false);
        assert(sl.size() == 3);
        assert(sl[0] == "hello");
        assert(sl[1] == "\"world, cpp\"");  // comma inside quotes preserved
        assert(sl[2] == "end");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // exsplit: different open/close (braces)
    TEST("exsplit (braces)");
    {
        auto sl = stringlist::exsplit("hello,{world, cpp},end", ",", "{", "}", false);
        assert(sl.size() == 3);
        assert(sl[0] == "hello");
        assert(sl[1] == "{world, cpp}");
        assert(sl[2] == "end");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // exsplit: remove binding
    TEST("exsplit (remove binding)");
    {
        auto sl = stringlist::exsplit("x,\"yy,zz\",w", ",", "\"", "\"", true);
        assert(sl.size() == 3);
        assert(sl[0] == "x");
        assert(sl[1] == "yy,zz");
        assert(sl[2] == "w");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // range-for iteration
    TEST("range-for iteration");
    {
        stringlist sl = {"one", "two", "three"};
        std::string concat;
        for (const auto& s : sl) concat += s;
        assert(concat == "onetwothree");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // pack / unpack
    TEST("pack / unpack");
    {
        stringlist original = {"hello world", "cpp", "test"};
        auto packed = original.pack();
        auto unpacked = stringlist::unpack(packed);
        assert(unpacked.size() == original.size());
        for (size_t i = 0; i < original.size(); ++i)
            assert(unpacked[i] == original[i]);
    }
    std::cout << "PASSED" << std::endl; ++passed;

    std::cout << "\n=== " << passed << " tests passed, " << failed << " failed ===" << std::endl;
    return failed > 0 ? 1 : 0;
}
