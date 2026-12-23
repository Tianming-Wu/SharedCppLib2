#include <framing.hpp>

#include <cassert>
#include <string>
#include <utility>
#include <vector>

namespace {

struct input_stream {
    std::string chunk;
    std::size_t reads = 0;

    std::size_t available() const { return chunk.size(); }

    std::string read(std::size_t count)
    {
        assert(count == chunk.size());
        ++reads;
        return std::exchange(chunk, {});
    }
};

} // namespace

int main()
{
    framing::delimiter_framer framer("\r\n");
    input_stream input{"first\r"};
    assert(framing::poll(input, framer).empty());
    assert(framing::poll(input, framer).empty());
    assert(input.reads == 1);

    input.chunk = "\nsecond\r\n\r\nunfinished";
    const std::vector<std::string> expected{"first", "second", ""};
    assert(framing::poll(input, framer) == expected);

    input.chunk = "\r";
    assert(framing::poll(input, framer).empty());
    input.chunk = "\n";
    assert(framing::poll(input, framer) == std::vector<std::string>{"unfinished"});

    assert(framer.push("abandoned").empty());
    framer.reset();
    assert(framer.push("new\r\n") == std::vector<std::string>{"new"});

    framing::delimiter_framer binary(std::string(1, '\0'));
    assert(binary.push(std::string_view("a\0b", 3)) == std::vector<std::string>{"a"});
    assert(binary.push(std::string_view("\0", 1)) == std::vector<std::string>{"b"});
}
