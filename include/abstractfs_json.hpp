#pragma once
#include "abstractfs_catalog.hpp"

namespace scl2::abstractfs {

// Optional SharedCppLib2::abstractfs_json adapter. The binary library has no JSON dependency.
std::string to_json(const catalog& tree);
catalog from_json(const std::string& text, const memory_limits& limits = {});
void save_json(const catalog& tree, const std::filesystem::path& path);
catalog load_json(const std::filesystem::path& path, const memory_limits& limits = {});

} // namespace scl2::abstractfs
