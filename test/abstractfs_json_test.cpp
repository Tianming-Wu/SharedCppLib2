#include <abstractfs_json.hpp>
#include <cassert>
using namespace scl2::abstractfs;

static void rejects(const std::string& text, const scl2::memory_limits& limits = {}) {
    try { (void)from_json(text, limits); } catch (const std::exception&) { return; }
    assert(false);
}

int main() {
    catalog tree;
    assert(tree.add(u8"标签/a", scl2::bytearray("a\0b")));
    assert(tree.link("alias", *tree.resolve(u8"标签/a")));
    assert(tree.add("empty", scl2::bytearray{}));
    assert(tree.add("disk", std::filesystem::absolute(u8"中文.jpg")));
    const auto text = to_json(tree);
    assert(text.find("YQBi") != std::string::npos);
    assert(from_json(text).dump() == tree.dump());
    assert(from_json(to_json(catalog{})).dump() == catalog{}.dump());
    save_json(tree, "tree.afs.json");
    auto restored = load_json("tree.afs.json");
    assert(restored.dump() == tree.dump());
    assert(*restored.resolve("alias") == *restored.resolve(u8"标签/a"));
    rejects(text, {.max_input_bytes = 10});
    rejects(text, {.max_output_bytes = 2});
    const std::string base = R"({"format":"SCL2AFS","version":1,"files":[{"base64":""}],"entries":)";
    for (const auto* entries : {
        R"([])", R"([{"name":"x","file":1}])", R"([{"name":"x","file":-1}])",
        R"([{"name":"x","file":0.0}])", R"([{"name":"../x","file":0}])",
        R"([{"name":"x","file":0},{"name":"x","file":0}])",
        R"([{"name":"x","file":0},{"name":"x/y","file":0}])",
        R"([{"name":"x","file":0,"file":0}])"}) rejects(base + entries + "}");
    rejects(R"({"format":"SCL2AFS","version":1,"files":[{"base64":"!!!="}],"entries":[{"name":"x","file":0}]})");
}
