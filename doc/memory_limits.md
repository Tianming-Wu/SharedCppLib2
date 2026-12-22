# memory_limits - Optional Resource Limits

+ Name: memory_limits
+ Namespace: `scl2`
+ Document Version: `0.1.0`

## CMake Info

| Item | Value |
|---------|---------|
| Namespace | `SharedCppLib2` |
| Library | `memory_limits` |

To include:
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(target SharedCppLib2::memory_limits)
```

## Description

Include `<SharedCppLib2/memory_limits.hpp>` for the limits and concepts. The example below also links against `SharedCppLib2::json2` and `SharedCppLib2::zlib`.
Existing calls keep their defaults. `memory_limits{}` and `compatible()` add no limits.
Zero is a real size limit. Existing format checks and JSON2's depth ceiling of 256 still apply.

```cpp
#include <SharedCppLib2/json2.hpp>
#include <SharedCppLib2/zlib.hpp>

auto limits = scl2::memory_limits::untrusted();
limits.max_depth = 48;
limits.max_output_bytes = 8u << 20;

auto data = scl2::decompress<scl2::zlib>(compressed, limits);
auto doc = scl2::json2::document::parse(
    data.toStdString(), scl2::json2::fidelity::semantic, limits);

static_assert(scl2::has_memory_limits<scl2::json2::document>);
static_assert(scl2::has_limited_decompression<scl2::zlib>);
```

## What is counted

The limits apply per operation. They measure logical sizes. Temporary copies, container capacity,
allocator overhead and user callbacks can raise peak memory above these numbers.

| Field | `untrusted()` | Consumers |
| --- | ---: | --- |
| `max_input_bytes` | 16 MiB | Document input, whole XKeyDB file, PNG file, pointer text and compressed zlib input |
| `max_output_bytes` | 64 MiB | Inflated bytes, XKeyDB raw payload, PNG scanlines and RGBA pixels checked separately |
| `max_depth` | 128 | Root at zero, including TOML dotted paths. For JSON Pointer this counts segments |
| `max_nodes` | 250,000 | Parsed values including duplicates, XML elements/attributes/children, TOML tables and values, new pointer slots, retained PNG ancillary chunks or XKeyDB keys |
| `max_pixels` | 16,777,216 | PNG width times height |
| `max_array_growth` | 65,536 | Slots added by one JSON Pointer segment |
| `max_string_bytes` | 4 MiB | Decoded JSON keys/strings, TOML key/string source content, XML names, attribute source values, text and CDATA |

Pass limits last to `json::fromString/fromFile`, `json2::document::parse/from_file`,
`xml2::document::parse` and `toml::fromString/fromFile`. Supply fidelity explicitly where supported.
Use the bounded file overload to check during reading. JSON Pointer checks path creation and mutation
separately, so pass limits to both `json_pointer(path, limits)` and `apply(root, limits)`.
Earlier path segments may already exist after a failed mutation. Parsing limits do not constrain
later edits, copying, serialization or user-built trees.

Catch `scl2::resource_limit_exceeded` and inspect `kind` and `limit`.
Call `db.set_memory_limits(limits)` before XKeyDB reads. Its lifecycle API uses
`xkeydb_error::ResourceLimit`. A provider without bounded decoding yields `UnsupportedFormat`
when an output cap is requested. A size inconsistent with the header yields `InvalidFormat`.

## Providers and standalone builds

`has_memory_limits<T>` recognizes a `memory_limits_type` alias or a `set_memory_limits` setter.
Use `has_memory_limit_setter<T>` for configurable objects and `accepts_memory_limits<F, Args...>`
for an unambiguous callable. For codecs use `has_limited_decompression<T>` or
`has_limited_streamed_decompression<T>`. `compression_provider::from<T>()` detects the overload,
or pass a third callback to `from`. It must enforce the bound before growing its result.
Use `hasLimitedDecompression()` to check an erased provider.

`zlib::stream_type(codec_dir::Decompress, limits)` accumulates input counts across updates.
Output is retained until the checksum passes. Discard the stream on failure.
`streamed_decompress<zlib>(in, out, limits)` uses the same checks. PNG always limits inflation
to the exact scanline size. A zlib input must contain one stream without a preset dictionary or suffix.

Standalone parsers keep the original API when copied without the two optional headers.
Copy `memory_limits.hpp` for bounded parsing and `limited_read.hpp` as well for bounded file reads.
Use the same header set in every translation unit and rebuild consumers after upgrading.
Code taking the address of an overloaded function may need an explicit signature.

## Network buffering

```cpp
auto policy = network::http::server_limits::untrusted();
policy.max_connections = 32;
server.set_limits(policy);
framing::delimiter_framer lines("\r\n", 8192);
```

The server preset allows 128 clients, 64 MiB of retained request and response bytes,
10 seconds for headers, 60 for the body, 30 idle and 60 for writes.
`tick()` checks deadlines and closes over-budget connections. Zero disables an individual timeout.
The existing 64 KiB header and 8 MiB body caps remain. A callback must budget its own work.
Framing excludes the delimiter, permits a split prefix and discards the pending frame on overflow.
The failing `push` throws and returns no frames. Bound the size of each incoming chunk separately.
