#include <string.hpp>
#include <stringlist.hpp>

#include <cassert>

int main()
{
    const scl2::string text = std::string("hello\nworld");
    const auto parts = text.split('\n');
    assert(parts.size() == 2);
    assert(parts[0] == "hello");
    assert(parts[1] == "world");
}
