#pragma once

#include <algorithm>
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

    /// Return every complete frame in order, excluding delimiters. Keep the incomplete tail.
    std::vector<std::string> push(std::string_view chunk)
    {
        if (chunk.empty()) return {};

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
    void reset() noexcept { pending_.clear(); }

private:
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
