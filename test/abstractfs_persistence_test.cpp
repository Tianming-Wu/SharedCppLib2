#include <abstractfs_catalog.hpp>
#include <cassert>
#include <crc32.hpp>
#include <fstream>

using scl2::abstractfs::catalog;
using scl2::bytearray;
namespace fs = std::filesystem;
static_assert(scl2::has_generic_dump_load<catalog>);

template<class F> void rejects(F fn) {
    try { fn(); } catch (const std::exception&) { return; }
    assert(false);
}

int main() {
    // Golden v1 frame, independent of the encoder.
    const bytearray empty("SCL2AFS\0\x01\0\0\0\x08\0\0\0\0\0\0\0"
                          "\x65\x22\xdf\x69\0\0\0\0\0\0\0\0");
    assert(catalog{}.dump() == empty);
    catalog tree;
    const auto disk = fs::absolute(u8"相册/照片.jpg");
    assert(tree.add("disk", disk));
    assert(tree.add(u8"目录/图", bytearray("a\0b")));
    assert(tree.link("alias", *tree.resolve(u8"目录/图")));
    assert(tree.add("other", bytearray("a\0b")));
    assert(tree.add("empty", bytearray{}));
    auto data = tree.dump();
    assert(data.readRawString(8) == std::string("SCL2AFS\0", 8));
    assert(data.read<std::uint8_t>() == 1);
    data.seekr(0);
    auto frames = data;
    frames.append(catalog{}.dump());
    catalog restored;
    restored.load(frames);
    assert(frames.tellr() == data.size() && restored.dump() == data);
    assert(*restored.resolve("alias") == *restored.resolve(u8"目录/图"));
    assert(*restored.resolve("alias") != *restored.resolve("other"));
    assert(std::get<fs::path>(**restored.resolve("disk")) == disk);
    assert(std::get<bytearray>(**restored.resolve("alias")) == bytearray("a\0b"));
    assert(std::get<bytearray>(**restored.resolve("empty")).empty());
    auto kept = *restored.resolve("alias");
    restored.load(frames);
    assert(!frames.remaining() && !restored.resolve("alias"));
    assert(std::get<bytearray>(*kept).size() == 3);

    tree.save("tree.afs");
    restored.load_file("tree.afs");
    assert(restored.dump() == data);
    for (auto i : {0, 8, 12, 20, 24}) {
        auto bad = data;
        bad[i] ^= std::byte{1};
        rejects([&] { restored.load(bad); });
        assert(bad.tellr() == 0 && restored.dump() == data);
    }
    // Valid CRC, invalid final record reference. Preserve a nonzero enclosing cursor.
    auto body = data.subarr(24, data.size() - 24);
    body[body.size() - 1] = std::byte{0xff};
    bytearray nested("prefix");
    nested.append(data.data(), 20);
    nested.append(scl2::crc32::hash(body));
    nested.append(body);
    nested.seekr(6);
    rejects([&] { restored.load(nested); });
    assert(nested.tellr() == 6 && restored.dump() == data);

    data.resize(data.size()-1);
    rejects([&] { restored.load(data); });
    assert(data.tellr() == 0);
    rejects([&] { restored.load_file("tree.afs", {.max_input_bytes = 3}); });
    rejects([&] { restored.load_file("tree.afs", {.max_output_bytes = 5}); });
    rejects([&] { restored.load_file("tree.afs", {.max_depth = 1}); });
    rejects([&] { restored.load_file("tree.afs", {.max_nodes = 2}); });
    assert(restored.dump() == tree.dump());
    std::ofstream("tree.afs.tmp") << "occupied";
    rejects([&] { catalog{}.save("tree.afs"); });
    assert(fs::file_size("tree.afs.tmp") == 8);
    fs::remove("tree.afs.tmp");
    restored.load_file("tree.afs");
    assert(restored.dump() == tree.dump());
    std::ofstream("tree.afs", std::ios::app | std::ios::binary) << 'x';
    rejects([&] { restored.load_file("tree.afs"); });
    assert(restored.dump() == tree.dump());
    catalog{}.save("tree.afs");
    restored.load_file("tree.afs");
    assert(!restored.resolve("alias"));
}
