/*
    zlib codec module for SharedCppLib2 — a self-contained, dependency-free
    DEFLATE / zlib implementation (RFC 1950 + RFC 1951).

    It is deliberately lightweight: compression uses fixed-Huffman blocks with
    a bounded LZ77 match finder, and automatically falls back to stored
    (uncompressed) blocks when compression would not help. Decompression is a
    DEFLATE inflate (stored / fixed / dynamic blocks) for a single zlib stream.
    Preset dictionaries, gzip framing and trailing data are unsupported.

    The class `scl2::zlib` is a provider for compression_api.hpp:

      - one-shot:  zlib::compress(data) / zlib::decompress(data)
      - streaming: zlib::stream_type(codec_dir) + update() + end()

    Output format is a zlib stream (2-byte header + raw DEFLATE + Adler-32),
    the same container PNG uses.
*/

#pragma once

#include "compression_api.hpp"
#include "memory_limits.hpp"
#include "bytearray.hpp"

namespace scl2 {

/// @brief zlib (RFC1950) compression provider.
class zlib {
public:
    /// Streaming block size hint used by generic_buffer_size().
    static constexpr size_t block_size = 32768;

    /// @brief Compress into a zlib stream.
    static scl2::bytearray compress(const scl2::bytearray& data);

    /// @brief Decompress a zlib stream back to the original bytes.
    /// @throws std::runtime_error if the data is not a valid zlib stream.
    static scl2::bytearray decompress(const scl2::bytearray& data);
    using memory_limits_type = memory_limits;
    static scl2::bytearray decompress(const scl2::bytearray& data, const memory_limits& limits);

    /// @brief Streaming codec. Compress direction emits DEFLATE blocks as
    ///        input is fed (constant memory); end() flushes the tail block.
    ///        Decompression consumes chunks incrementally and retains the output
    ///        until Adler-32 verification. Discard the stream after a failure.
    class stream_type {
    public:
        stream_type(codec_dir dir);
        /// Limits apply to decompression only, across all updates.
        stream_type(codec_dir dir, const memory_limits& limits);
        ~stream_type();

        stream_type(const stream_type&) = delete;
        stream_type& operator=(const stream_type&) = delete;

        /// @brief Feed a chunk; returns bytes produced (possibly empty).
        scl2::bytearray update(const scl2::bytearray& data);
        /// @brief Finish the stream; returns the flushed tail (if any).
        scl2::bytearray end();

    private:
        struct Impl;
        Impl* m_;
    };
};

} // namespace scl2
