#pragma once

#include "memory_limits.hpp"
#include <filesystem>
#include <fstream>
#include <string>

namespace scl2::detail {
inline std::string read_limited_text(const std::filesystem::path& path, const memory_limits& limits) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open input file");
    std::string result;
    char buf[8192];
    while (file.read(buf, sizeof buf) || file.gcount()) {
        const auto n = static_cast<std::size_t>(file.gcount());
        check_limit(limit_kind::input_bytes, limits.max_input_bytes, result.size(), n);
        result.append(buf, n);
    }
    if (!file.eof() || file.bad()) throw std::runtime_error("input read failed");
    return result;
}
} // namespace scl2::detail
