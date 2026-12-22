#pragma once

#include <algorithm>
#if __has_include("memory_limits.hpp")
#include "memory_limits.hpp"
#endif
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace framing {

class delimiter_framer {
public:
    explicit delimiter_framer(std::string delimiter = "\n")
        : delimiter_(std::move(delimiter))
    {
        if (delimiter_.empty()) throw std::invalid_argument("empty frame delimiter");
    }

    /// Limit payload bytes per frame. A split delimiter is not part of the payload.
    delimiter_framer(std::string delimiter, std::size_t max_frame_bytes)
        : delimiter_framer(std::move(delimiter))
    {
        max_frame_ = max_frame_bytes;
        prefix_.resize(delimiter_.size());
        for (std::size_t i = 1, j = 0; i < delimiter_.size(); ++i) {
            while (j && delimiter_[i] != delimiter_[j]) j = prefix_[j - 1];
            if (delimiter_[i] == delimiter_[j]) ++j;
            prefix_[i] = j;
        }
    }

    /// Return every complete frame in order, excluding delimiters. Keep the incomplete tail.
    std::vector<std::string> push(std::string_view chunk)
    {
        if (chunk.empty()) return {};
        if (!prefix_.empty()) return push_limited(chunk);

        // A new match can begin in the previously buffered delimiter prefix.
        const auto overlap = std::min(pending_.size(), delimiter_.size() - 1);
        auto match = pending_.size() - overlap;
        pending_.append(chunk);

        std::vector<std::string> frames;
        std::size_t start = 0;
        while ((match = pending_.find(delimiter_, match)) != std::string::npos) {
            frames.emplace_back(pending_, start, match - start);
            start = match + delimiter_.size();
            match = start;
        }
        pending_.erase(0, start);
        return frames;
    }

    /// Discard the incomplete frame when the input is reset or replaced.
    void reset() noexcept { pending_.clear(); matched_ = 0; }

private:
    std::vector<std::string> push_limited(std::string_view chunk)
    {
        std::vector<std::string> frames;
        for (const char c : chunk) {
            while (matched_ && delimiter_[matched_] != c) matched_ = prefix_[matched_ - 1];
            if (delimiter_[matched_] == c) ++matched_;
            if (matched_ == delimiter_.size()) {
                pending_.resize(pending_.size() - (matched_ - 1));
                matched_ = 0;
                frames.push_back(std::exchange(pending_, {}));
            } else {
                if (pending_.size() >= matched_ && pending_.size() - matched_ >= max_frame_) {
                    reset();
#if __has_include("memory_limits.hpp")
                    throw scl2::resource_limit_exceeded(scl2::limit_kind::frame_bytes, max_frame_);
#else
                    throw std::length_error("frame exceeds payload limit");
#endif
                }
                pending_.push_back(c);
            }
        }
        return frames;
    }

    std::size_t max_frame_ = std::size_t(-1);
    std::size_t matched_ = 0;
    std::vector<std::size_t> prefix_;
    std::string delimiter_;
    std::string pending_;
};

/// Read one chunk from an available()/read(size_t) stream, such as scl2::serial.
/// A custom framer can supply push(std::string_view) returning complete messages.
template<class Stream, class Framer>
auto poll(Stream& stream, Framer& framer) -> decltype(framer.push(std::string_view{}))
{
    const auto size = std::min<std::size_t>(stream.available(), 4096);
    if (size == 0) return {};

    const auto bytes = stream.read(size);
    if (bytes.size() == 0) return {};
    return framer.push({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
}

} // namespace framing
