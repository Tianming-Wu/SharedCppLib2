#include <resourced.hpp>
#include <algorithm>
#include <cassert>
#include <fstream>
#include <sstream>

using namespace scl2;
namespace fs = std::filesystem;

static void write_pack(const bytearray& bytes) {
    std::ofstream out("fixture.pack", std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    assert(out);
}

static void rejects(const bytearray& bytes) {
    assert(!ResourceView::parse(bytes));
    ResourcePack pack;
    pack.add("old", bytearray{});
    try {
        pack.load(bytes);
        assert(false);
    } catch (const std::runtime_error&) {}
    assert(pack.contains("old") && bytes.tellr() == 0);
    write_pack(bytes);
    assert(!res::mount_pack_file("invalid", "fixture.pack"));
}

int main() {
    ResourceManager registry;
    ResourcePack base;
    base.add("a", bytearray("builtin"));
    base.add("b", bytearray("default"));
    const auto blob = base.dump();
    ResourcePack other;
    other.add("a", bytearray("external"));
    other.add("b", bytearray("external"));
    const auto disk = other.dump();
    write_pack(disk);
    fs::create_directories("loose/sub");
    std::ofstream("loose/a") << "loose";
    std::ofstream("loose/b") << "loose";
    std::ofstream("loose/sub/c") << "nested";

    constexpr std::string_view key = "a";
    assert(res::mount_directory("early", "loose"));
    assert(!res::mount_builtin(blob, "base", {.protected_names = {key, "missing"}}));
    assert(res::mount_builtin(blob, "base", {.protected_names = {key}}));
    assert(!res::mount("other", other, {.protected_names = {key}}));
    assert(res::mount("other", other));
    assert(res::text(key) == "builtin" && res::text("b") == "external");
    assert(res::mount_pack_file("sidecar", "fixture.pack"));
    assert(res::text(key) == "builtin" && res::text("b") == "external");
    assert(res::mount_directory("late", "loose"));
    assert(res::text(key) == "builtin" && res::text("b") == "loose");
    assert(res::view(key)->data() == blob.data() + base.info(key)->offset);
    assert(!res::view("b") && res::info("b")->overridable);
    assert(res::contains(key) && !res::info(key)->overridable && res::info(key)->source == "base");
    assert(std::ranges::count(res::names(), string("a")) == 1);
    assert(!res::unmount("base") && res::unmount("late"));
    assert(res::text(key) == "builtin");
    const auto cwd = fs::current_path();
    fs::current_path("loose");
    assert(res::text("b") == "external" && res::info("b")->source == "sidecar");
    fs::current_path(cwd);
    fs::resize_file("fixture.pack", disk.size() - 1);
    assert(!res::get("b") && !res::mount_pack_file("short", "fixture.pack"));
    registry.clear();
    assert(registry.mount("owned", base, ResourceMountOptions{{key}}));
    assert(res::mount_directory("flat", "loose", false));
    assert(!res::contains("sub/c") && !res::info("sub/c") && !res::get("sub/c"));
    assert(res::text(key) == "builtin" && res::text("b") == "loose");

    auto bad = blob;
    bad.resize(bad.size() - 1);
    rejects(bad);
    bad = blob;
    bad[33] = bad[20]; // duplicate one-byte keys
    rejects(bad);
    bad = blob;
    bad[16] = std::byte{0};
    rejects(bad);
    bad = blob;
    std::fill_n(bad.data() + 21, 8, std::byte{0xff});
    rejects(bad);
    auto joined = blob;
    joined.append(disk);
    ResourcePack parsed;
    parsed.load(joined);
    assert(joined.tellr() == blob.size());
    parsed.load(joined);
    assert(joined.tellr() == joined.size());
}
