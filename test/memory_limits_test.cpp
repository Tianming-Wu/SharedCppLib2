#include "json.hpp"
#include "json2.hpp"
#include "xml2.hpp"
#include "toml.hpp"
#include "png.hpp"
#include "xkeydb.hpp"
#include "zlib.hpp"
#include "framing.hpp"
#include <cassert>
#include <fstream>
#include <sstream>
#include <random>

using namespace scl2;

static_assert(has_memory_limits<zlib> && has_memory_limits<png>);
static_assert(has_memory_limit_setter<xkeydb::database>);
static_assert(has_limited_decompression<zlib> && !has_limited_decompression<png>);
static_assert(!has_memory_limits<int>);

template<class F>
void exceeds(limit_kind kind, F f) {
    try { f(); }
    catch (const resource_limit_exceeded& e) { assert(e.kind == kind); return; }
    assert(false);
}

void roundtrip(const bytearray& encoded, const bytearray& raw) {
    memory_limits limits{encoded.size(), raw.size()};
    assert(decompress<zlib>(encoded, limits) == raw);
    zlib::stream_type decoder(codec_dir::Decompress, limits);
    for (size_t i = 0; i < encoded.size(); ++i) {
        auto out = decoder.update(encoded.subarr(i, 1));
        if (i + 1 == encoded.size()) assert(out == raw);
        else assert(out.empty());
    }
    assert(decoder.end().empty());
    if (!raw.empty()) {
        --limits.max_output_bytes;
        exceeds(limit_kind::output_bytes, [&] { zlib::decompress(encoded, limits); });
        ++limits.max_output_bytes;
    }
    --limits.max_input_bytes;
    zlib::stream_type limited(codec_dir::Decompress, limits);
    limited.update(encoded.subarr(0, 1));
    exceeds(limit_kind::input_bytes, [&] { limited.update(encoded.subarr(1)); });
}

void compression_tests() {
    roundtrip(zlib::compress({}), {});
    const bytearray raw(std::string(70000, 'A'));
    roundtrip(zlib::compress(raw), raw);
    // Stored and dynamic blocks produced by Python's zlib.
    roundtrip(bytearray::fromHex("7801010500faff68656c6c6f062c0215"), bytearray(std::string("hello")));
    std::string text;
    for (int i = 0; i < 200; ++i) text += "abcdefghijklmnopqrstuvwxyz";
    roundtrip(bytearray::fromHex("789cedc9b70180200000b05bb17711ecd73bfb43b226146555376dd70fe3342f6bdc52de8ff3ba9f3718638c31c618638c31c61863cc6f3eda76b0b1"), bytearray(text));
    std::mt19937 random(7);
    std::string mixed(32768, 'a');
    for (int i = 0; i < 32768; ++i) mixed.push_back(static_cast<char>(random()));
    const auto blocks = zlib::compress(bytearray(mixed));
    std::istringstream input(blocks.toStdString());
    std::ostringstream output;
    streamed_decompress<zlib>(input, output, {.max_output_bytes = mixed.size()});
    assert(output.str() == mixed);
    zlib::stream_type truncated(codec_dir::Decompress);
    truncated.update(bytearray::fromHex("78"));
    try { truncated.end(); assert(false); } catch (const std::runtime_error&) {}
    auto damaged = zlib::compress(raw);
    damaged[damaged.size() - 1] ^= std::byte{1};
    try { zlib::decompress(damaged); assert(false); } catch (const std::runtime_error&) {}
    const auto legacy = compression_provider::from({}, [](const bytearray& b) { return b; });
    assert(!legacy.hasLimitedDecompression());
    try { legacy.decompress(raw, {}); assert(false); } catch (const std::runtime_error&) {}
    bool called = false;
    const auto bounded = compression_provider::from({}, {}, [&](const bytearray& b, const memory_limits& l) {
        called = l.max_output_bytes == b.size();
        return b;
    });
    assert(bounded.decompress(raw, {.max_output_bytes = raw.size()}) == raw && called);
    png image;
    image.resize(3, 2);
    for (bool interlace : {false, true}) {
        auto bytes = image.encode({.format = png::mode::rgba, .interlace = interlace});
        assert(png::decode(bytes, {.max_pixels = 6}).width() == 3);
        exceeds(limit_kind::pixels, [&] { png::decode(bytes, {.max_pixels = 5}); });
        exceeds(limit_kind::output_bytes, [&] { png::decode(bytes, {.max_output_bytes = 23}); });
    }
}

void document_tests() {
    const memory_limits limits{.max_depth = 1, .max_nodes = 3};
    json::fromString("[0,1]", limits);
    exceeds(limit_kind::depth, [&] { json::fromString("[[1]]", limits); });
    exceeds(limit_kind::nodes, [&] { json::fromString("[0,1,2]", limits); });
    exceeds(limit_kind::depth, [&] { json_pointer("/x/y", limits); });
    json_value root;
    exceeds(limit_kind::array_growth, [&] { json_pointer("/2").apply(root, {.max_array_growth = 2}); });
    assert(root.is_null());
    json_pointer("/2").apply(root, {.max_array_growth = 3});
    assert(root.array_size() == 3);
    const auto semantic = json2::fidelity::semantic;
    auto doc = json2::document::parse(R"({"a":1,"a":2})", semantic, limits);
    assert(doc.to_compact_string() == R"({"a":1})");
    exceeds(limit_kind::nodes, [&] { json2::document::parse("[0,1,2]", semantic, limits); });
    exceeds(limit_kind::depth, [&] { json2::document::parse("[[1]]", semantic, limits); });
    xml2::document::parse("<r a='1'><s/></r>", xml2::fidelity::raw, limits);
    exceeds(limit_kind::depth, [&] {
        xml2::document::parse("<r><s><t/></s></r>", xml2::fidelity::raw, limits);
    });
    toml::fromString("a=1", fidelity::raw, limits);
    exceeds(limit_kind::depth, [&] { toml::fromString("a.b=1", fidelity::raw, limits); });
    exceeds(limit_kind::depth, [&] { toml::fromString("a=[1]", fidelity::raw, limits); });
    const memory_limits small{.max_string_bytes = 2};
    exceeds(limit_kind::string_bytes, [&] { json::fromString(R"("\u20ac")", small); });
    exceeds(limit_kind::string_bytes, [&] { json2::document::parse(R"("abc")", semantic, small); });
    exceeds(limit_kind::string_bytes, [&] { xml2::document::parse("<a>abc</a>", xml2::fidelity::raw, small); });
    exceeds(limit_kind::string_bytes, [&] { toml::fromString("a='abc'", fidelity::raw, small); });
    const auto path = "limited-input.json";
    assert(!std::filesystem::exists(path));
    std::ofstream(path, std::ios::binary) << "[1]";
    exceeds(limit_kind::input_bytes, [&] { json2::document::from_file(path, semantic, {.max_input_bytes = 2}); });
    json2::document::from_file(path, semantic, {.max_input_bytes = 3});
    std::filesystem::remove(path);
}

void database_tests() {
    using namespace xkeydb;
    const auto path = "limited-read.xkeydb";
    assert(!std::filesystem::exists(path));
    {
        database db(path);
        db.initialize({.compress = compress_algo::zlib});
        assert(db.setValue(std::string_view("key"), variant{}) == xkeydb_error::None);
        db.close();
    }
    {
        database db(path);
        db.set_memory_limits({.max_output_bytes = 0});
        try { db.open(); assert(false); }
        catch (const xkeydb_exception& e) { assert(e.code() == xkeydb_error::ResourceLimit); }
        db.set_memory_limits(memory_limits::untrusted());
        db.open();
        assert(db.keyCount() == 1);
    }
    std::filesystem::remove(path);
}

int main() {
    compression_tests();
    document_tests();
    database_tests();
    framing::delimiter_framer frames("aab", 2);
    assert(frames.push("12aa").empty());
    assert(frames.push("b34aab").size() == 2);
    exceeds(limit_kind::frame_bytes, [&] { frames.push("12aaa"); });
    assert(frames.push("aab").front().empty());
}
