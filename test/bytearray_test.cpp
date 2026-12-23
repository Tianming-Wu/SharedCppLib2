#include <bytearray.hpp>

#include <cassert>
#include <cstdint>

int main()
{
    const scl2::bytearray bytes(64, std::byte{0x01});
    const auto view = scl2::bytearray_view(bytes).subview(32);
    auto tail = bytes.subarr(32);
    assert(view.size() == 32);
    assert(view.data() == bytes.data() + 32);
    assert(tail.size() == view.size());
    assert(tail.toHex() == bytes.toHex(32));
    assert(tail.read<std::uint32_t>() == 0x01010101);
}
