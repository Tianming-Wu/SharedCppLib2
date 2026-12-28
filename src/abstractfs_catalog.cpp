#include "abstractfs_internal.hpp"
#include "crc32.hpp"
#include "encoding.hpp"
#include "fileio.hpp"
#include <bit>
#include <fstream>
#include <limits>
#include <unordered_map>

namespace scl2::abstractfs {
namespace fs = std::filesystem;

namespace {
constexpr std::string_view magic("SCL2AFS\0", 8);
constexpr std::uint32_t version = 1;
constexpr std::size_t header_size = 8 + 4 + 8 + 4;

std::uint32_t count32(std::size_t n) {
    if (n > UINT32_MAX) throw std::length_error("afs: count exceeds v1 field width");
    return static_cast<std::uint32_t>(n);
}

template<std::unsigned_integral T>
T little(T value) {
    if constexpr (std::endian::native == std::endian::big) return std::byteswap(value);
    return value;
}

void put_text(bytearray& out, const std::string& text) {
    out.append(little(count32(text.size())));
    out.append(reinterpret_cast<const std::byte*>(text.data()), text.size());
}

std::string get_text(const bytearray& in, const memory_limits& limits) {
    const auto n = little(in.read<std::uint32_t>());
    check_limit(limit_kind::string_bytes, limits.max_string_bytes, n);
    return in.readRawString(n);
}
} // namespace

namespace detail {

std::string encode_path(const fs::path& path, bool logical) {
    const auto u8 = logical ? path.generic_u8string() : path.u8string();
    std::string result(reinterpret_cast<const char*>(u8.data()), u8.size());
    if (!is_valid_utf8(result) || result.find('\0') != result.npos)
        throw std::runtime_error("afs: invalid UTF-8 path");
    return result;
}

fs::path decode_path(const std::string& text, bool logical) {
    if (text.empty() || !is_valid_utf8(text) || text.find('\0') != text.npos)
        throw std::runtime_error("afs: invalid path");
    fs::path path(std::u8string(text.begin(), text.end()));
    if (logical && encode_path(path, true) != text)
        throw std::runtime_error("afs: expected canonical virtual path");
    return path;
}

snapshot snapshot::capture(const catalog& tree) {
    snapshot result;
    std::unordered_map<const file_target*, std::uint32_t> ids;
    auto visit = [&](auto& self, const catalog::node& node, const fs::path& name) -> void {
        if (node.file) {
            const auto [it, fresh] = ids.try_emplace(node.file.get(), count32(result.files.size()));
            if (fresh) result.files.push_back(node.file);
            result.entries.emplace_back(encode_path(name, true), it->second);
        }
        for (const auto& [part, child] : node.children) self(self, child, name / part);
    };
    visit(visit, tree.root_, {});
    return result;
}

catalog snapshot::restore(const memory_limits& limits) const {
    catalog result;
    std::vector<bool> used(files.size());
    std::size_t nodes = files.size();
    for (const auto& [name, id] : entries) {
        if (id >= files.size()) throw std::runtime_error("afs: unknown file ID");
        const auto key = decode_path(name, true);
        const auto depth = static_cast<std::size_t>(std::distance(key.begin(), key.end()));
        check_limit(limit_kind::depth, limits.max_depth, depth);
        check_limit(limit_kind::nodes, limits.max_nodes, nodes, depth);
        nodes += depth;
        if (!result.link(key, files[id])) throw std::runtime_error("afs: invalid or conflicting entry");
        used[id] = true;
    }
    for (bool linked : used)
        if (!linked) throw std::runtime_error("afs: unreferenced file record");
    return result;
}

// Only remove a staging file created by this call. A failed write or close must
// never reach replaceFile, even when the stream has already accepted some bytes.
void save_bytes(const fs::path& path, bytearray_view data) {
    if (data.size() > std::numeric_limits<std::streamsize>::max())
        throw std::length_error("afs: file too large");
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::noreplace);
    if (!out) throw std::runtime_error("afs: cannot create temporary file");
    try {
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out) throw std::runtime_error("afs: incomplete write");
        flushFile(tmp);
        replaceFile(tmp, path);
    } catch (...) {
        if (out.is_open()) out.close();
        std::error_code ignored;
        fs::remove(tmp, ignored);
        throw;
    }
}
} // namespace detail

bytearray catalog::dump() const {
    const auto image = detail::snapshot::capture(*this);
    bytearray body;
    body.append(little(count32(image.files.size())));
    body.append(little(count32(image.entries.size())));
    for (const auto& file : image.files) {
        if (const auto* disk = std::get_if<fs::path>(file.get())) {
            body.appendByte(0);
            put_text(body, detail::encode_path(*disk, false));
        } else {
            const auto& bytes = std::get<bytearray>(*file);
            body.appendByte(1);
            body.append(little(static_cast<std::uint64_t>(bytes.size())));
            body.append(bytes);
        }
    }
    for (const auto& [name, id] : image.entries) {
        put_text(body, name);
        body.append(little(id));
    }
    bytearray out(magic.data(), magic.size());
    out.append(little(version));
    out.append(little(static_cast<std::uint64_t>(body.size())));
    out.append(crc32::hash(body));
    out.append(body);
    return out;
}

void catalog::load(const bytearray& input, const memory_limits& limits) {
    auto guard = input.rp_guard();
    if (input.readRawString(magic.size()) != magic || little(input.read<std::uint32_t>()) != version)
        throw std::runtime_error("afs: unknown signature or version");
    const auto length = little(input.read<std::uint64_t>());
    const auto checksum = input.readBytes(4);
    if (length > input.remaining()) throw std::runtime_error("afs: truncated payload");
    check_limit(limit_kind::input_bytes, limits.max_input_bytes, header_size, static_cast<std::size_t>(length));
    const auto body = input.readBytes(static_cast<std::size_t>(length));
    if (crc32::hash(body) != checksum) throw std::runtime_error("afs: checksum mismatch");

    detail::snapshot image;
    const auto files = little(body.read<std::uint32_t>());
    const auto entries = little(body.read<std::uint32_t>());
    check_limit(limit_kind::nodes, limits.max_nodes, files, entries);
    if (files > entries) throw std::runtime_error("afs: too few directory entries");
    std::size_t total = 0;
    for (std::uint32_t i = 0; i < files; ++i) {
        const auto kind = body.read<std::uint8_t>();
        if (kind == 0) {
            auto path = detail::decode_path(get_text(body, limits), false);
            image.files.push_back(std::make_shared<const file_target>(std::move(path)));
        } else if (kind == 1) {
            const auto size = little(body.read<std::uint64_t>());
            if (size > body.remaining()) throw std::runtime_error("afs: truncated inline file");
            const auto n = static_cast<std::size_t>(size);
            check_limit(limit_kind::output_bytes, limits.max_output_bytes, total, n);
            total += n;
            image.files.push_back(std::make_shared<const file_target>(body.readBytes(n)));
        } else throw std::runtime_error("afs: unknown file kind");
    }
    for (std::uint32_t i = 0; i < entries; ++i) {
        auto name = get_text(body, limits);
        image.entries.emplace_back(std::move(name), little(body.read<std::uint32_t>()));
    }
    if (body.remaining()) throw std::runtime_error("afs: excess payload");
    *this = image.restore(limits);
    guard.release();
}

void catalog::save(const fs::path& path) const {
    const auto bytes = dump();
    detail::save_bytes(path, bytes);
}

void catalog::load_file(const fs::path& path, const memory_limits& limits) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const std::streamoff length = in.tellg();
    if (length < static_cast<std::streamoff>(header_size) ||
        static_cast<std::uint64_t>(length) > SIZE_MAX || length > std::numeric_limits<std::streamsize>::max() ||
        !in.seekg(0))
        throw std::runtime_error("afs: cannot size file");
    check_limit(limit_kind::input_bytes, limits.max_input_bytes, static_cast<std::size_t>(length));
    bytearray bytes(static_cast<std::size_t>(length));
    if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(length)))
        throw std::runtime_error("afs: incomplete file read");
    catalog parsed;
    parsed.load(bytes, limits);
    if (bytes.remaining()) throw std::runtime_error("afs: trailing bytes");
    *this = std::move(parsed);
}
} // namespace scl2::abstractfs
