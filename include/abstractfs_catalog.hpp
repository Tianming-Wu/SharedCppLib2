#pragma once

#include "filesystem.hpp"
#include "bytearray.hpp"
#include "memory_limits.hpp"
#include <map>
#include <memory>
#include <variant>

namespace scl2::abstractfs {

namespace detail { struct snapshot; }

// A path identifies a directory entry. Several entries may share one immutable
// reference, and a resolved reference may outlive the entire catalog.
using file_target = std::variant<std::filesystem::path, bytearray>;
using file_handle = std::shared_ptr<const file_target>;

class catalog {
    friend struct detail::snapshot;
    using key = std::filesystem::path;
    struct node {
        file_handle file;
        std::map<key, node> children;
    };
    node root_;

    // Relative, canonical keys only. The empty key is the root directory.
    static bool valid(const key& name) {
        if (name.has_root_path() || name.native().find(key::value_type{}) != key::string_type::npos)
            return false;
        std::size_t depth = 0;
        // A drive-qualified component can replace the prefix when capture() joins the path.
        for (const auto& part : name)
            if (++depth > 128 || part.has_root_path() || part.empty() || part == "." || part == "..")
                return false;
        return true;
    }

    std::expected<const node*, std::error_code> lookup(const key& name) const {
        if (!valid(name)) return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        auto current = &root_;
        for (const auto& part : name) {
            if (current->file) return std::unexpected(std::make_error_code(std::errc::not_a_directory));
            const auto it = current->children.find(part);
            if (it == current->children.end())
                return std::unexpected(std::make_error_code(std::errc::no_such_file_or_directory));
            current = &it->second;
        }
        return current;
    }

public:
    static constexpr std::string_view extension = ".afs";

    // A bytearray may contain consecutive frames. Failed loads preserve the cursor and catalog.
    bytearray dump() const;
    void load(const bytearray& input, const memory_limits& limits = {});
    // Disk files hold exactly one frame. Paths are used as supplied.
    void save(const std::filesystem::path& path) const;
    void load_file(const std::filesystem::path& path, const memory_limits& limits = {});

    // Parent directories are implicit. A file can never replace a directory or another file.
    bool link(const key& name, file_handle target) {
        if (!target || name.empty() || !valid(name)) return false;
        if (const auto* disk = std::get_if<key>(target.get()); disk &&
            (!disk->is_absolute() || disk->native().find(key::value_type{}) != key::string_type::npos))
            return false;
        auto current = &root_;
        for (const auto& part : name) {
            if (current->file) return false;
            current = &current->children[part];
        }
        if (current->file || !current->children.empty()) return false;
        current->file = std::move(target);
        return true;
    }

    bool add(const key& name, file_target target) {
        return link(name, std::make_shared<const file_target>(std::move(target)));
    }

    std::expected<file_handle, std::error_code> resolve(const key& name) const {
        const auto result = lookup(name);
        if (!result) return std::unexpected(result.error());
        if (!(*result)->file) return std::unexpected(std::make_error_code(std::errc::is_a_directory));
        return (*result)->file;
    }

    friend scl2::filesystem::directory_listing list_directory(const catalog&, const key&);
};

inline scl2::filesystem::directory_listing list_directory(const catalog& tree, const std::filesystem::path& name) {
    const auto result = tree.lookup(name);
    if (!result) return std::unexpected(result.error());
    if ((*result)->file) return std::unexpected(std::make_error_code(std::errc::not_a_directory));
    std::vector<scl2::filesystem::directory_item> entries;
    entries.reserve((*result)->children.size());
    using kind = std::filesystem::file_type;
    for (const auto& [part, child] : (*result)->children)
        entries.push_back({part, child.file ? kind::regular : kind::directory});
    return entries;
}

} // namespace scl2::abstractfs

namespace scl2::filesystem {
using abstractfs::list_directory;
}
