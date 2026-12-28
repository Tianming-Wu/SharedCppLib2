#pragma once
#include "abstractfs_catalog.hpp"

namespace scl2::abstractfs::detail {

struct snapshot {
    std::vector<file_handle> files;
    std::vector<std::pair<std::string, std::uint32_t>> entries;

    static snapshot capture(const catalog& tree);
    catalog restore(const memory_limits& limits) const;
};

std::string encode_path(const std::filesystem::path& path, bool logical);
std::filesystem::path decode_path(const std::string& text, bool logical);
void save_bytes(const std::filesystem::path& path, bytearray_view data);

} // namespace scl2::abstractfs::detail
