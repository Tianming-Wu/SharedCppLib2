#include "abstractfs_json.hpp"
#include "abstractfs_internal.hpp"
#include "json2.hpp"
#include "limited_read.hpp"
#include <algorithm>

namespace scl2::abstractfs {
namespace fs = std::filesystem;
using json2::value;

std::string to_json(const catalog& tree) {
    const auto image = detail::snapshot::capture(tree);
    json2::document doc;
    auto& root = doc.root();
    root["format"] = "SCL2AFS";
    root["version"] = 1;
    auto files = value::make_array();
    for (const auto& file : image.files) {
        auto record = value::make_object();
        if (const auto* disk = std::get_if<fs::path>(file.get()))
            record["path"] = detail::encode_path(*disk, false);
        else
            record["base64"] = std::get<bytearray>(*file).toBase64();
        files.push_back(std::move(record));
    }
    root["files"] = std::move(files);
    auto entries = value::make_array();
    for (const auto& [name, id] : image.entries) {
        auto entry = value::make_object();
        entry["name"] = name;
        entry["file"] = id;
        entries.push_back(std::move(entry));
    }
    root["entries"] = std::move(entries);
    return doc.to_string();
}

catalog from_json(const std::string& text, const memory_limits& limits) {
    auto parser_limits = limits;
    parser_limits.max_depth = std::min<std::size_t>(8, limits.max_depth);
    // Raw mode retains duplicate fields so shape checks reject ambiguous objects.
    const auto doc = json2::document::parse(text, json2::fidelity::raw, parser_limits);
    const auto& root = doc.root();
    if (!root.is_object() || root.members().size() != 4 ||
        root.at("format").as_string() != "SCL2AFS" ||
        !root.at("version").is_int() || root.at("version").as_int() != 1)
        throw std::runtime_error("afs: unknown JSON format or version");
    const auto& files = root.at("files").items();
    const auto& entries = root.at("entries").items();
    if (files.size() > entries.size() || entries.size() > UINT32_MAX)
        throw std::runtime_error("afs: invalid JSON counts");

    detail::snapshot image;
    std::size_t total = 0;
    for (const auto& item : files) {
        const auto& fields = item.val.members();
        if (fields.size() != 1) throw std::runtime_error("afs: expected one file field");
        const auto& field = fields.front();
        const auto& data = field.val.as_string();
        if (field.key == "path") {
            auto path = detail::decode_path(data, false);
            image.files.push_back(std::make_shared<const file_target>(std::move(path)));
        } else if (field.key == "base64") {
            if (data.size() % 4) throw std::runtime_error("afs: missing Base64 padding");
            const auto size = data.size() / 4 * 3 - data.ends_with('=') - data.ends_with("==");
            check_limit(limit_kind::output_bytes, limits.max_output_bytes, total, size);
            auto bytes = bytearray::fromBase64(data);
            if (bytes.toBase64() != data) throw std::runtime_error("afs: invalid Base64");
            total += bytes.size();
            image.files.push_back(std::make_shared<const file_target>(std::move(bytes)));
        } else throw std::runtime_error("afs: unknown JSON file kind");
    }
    for (const auto& item : entries) {
        const auto& entry = item.val;
        if (entry.members().size() != 2 || !entry.at("file").is_int())
            throw std::runtime_error("afs: invalid JSON entry");
        const auto id = entry.at("file").as_int();
        if (id < 0 || id > UINT32_MAX) throw std::runtime_error("afs: invalid JSON file ID");
        image.entries.emplace_back(entry.at("name").as_string(), static_cast<std::uint32_t>(id));
    }
    return image.restore(limits);
}

void save_json(const catalog& tree, const fs::path& path) {
    const auto text = to_json(tree);
    detail::save_bytes(path, bytearray_view(text.data(), text.size()));
}

catalog load_json(const fs::path& path, const memory_limits& limits) {
    return from_json(scl2::detail::read_limited_text(path, limits), limits);
}
} // namespace scl2::abstractfs
