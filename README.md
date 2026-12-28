# SHARED CPP Library 2 (SharedCppLib2)

Other languages: [中文](README-zh_CN.md)

**Author**: Tianming ([GitHub](https://github.com/Tianming-Wu))

**Project Page**: [GitHub Repository](https://github.com/Tianming-Wu/SharedCppLib2)

The [event subsystem](event/README.md) is optional. Enable it with `-DSCL2_BUILD_EVENT=ON` or build it independently with `cmake -S event -B build/event-only`.

> [!NOTE]
> This library is a dependency for many of my projects. You need to install it first to use those projects, or utilize [automatic dependency fetching](doc/cmake/autofetch.md).

> [!WARNING]
> If you encounter some strange behavior, just MAKE SURE you are using the right build configuration (Debug/Release) for both the library and your project. This is a common mistake that can cause the old bugs to appear even after you updated the library, since this library was configured to keep the binaries at the same time for both Debug and Release (for easier development).

> [!NOTE]
> Because of some poor version management strategy taken in the early development, some commits (or even tags) may not compile (or on certain platforms). If you encounter some compilation errors without modifying the source code, please fire an issue on GitHub and I will try to fix it.

**Free software with NO WARRANTY.** Some modules may be incomplete.

You may use this library for personal or commercial purposes. Attribution is appreciated but not required.

## Overview

A collection of modern C++ utility libraries designed for performance and ease of use. Built with C++23 standard.

Some modules of this project are basically re-inventing the wheel. The purpose is to learn something.

This library is building on top of the standard library, with its own convenient set of APIs. The SharedCppLib2 API is designed for extremely easy use, and it is not hard to learn. Check [API Reference](doc/api_reference.md) for details.

I still tried to make the API design as good (friendly, easy-to-use) as possible.

## Core Modules

- **[`ansiio`](doc/ansi.md)** - ANSI terminal output and formatting
- **[`color`](doc/color.md)** - Color types, constants and conversions
- **[`stringlist`](doc/stringlist.md)** - Enhanced string manipulation with Qt-inspired API
- **[arguments](doc/arguments.md)** - Declarative command-line parsing with typed options, positional arguments and nested commands
- **[i18n](doc/i18n.md)** - JSON language catalogs
- **[`translation`](doc/translation.md)** - Embedded .lang catalogs, deferred formatting and optional resource packs
- **[`aes`](doc/aes.md)** - AES encryption (128/192/256-bit, ECB/CBC)
- **`base64`** - Base64 encoding and decoding utilities
- **[`bytearray`](doc/bytearray.md)** - Binary data management and serialization
- **[`sha256`](doc/sha256.md)** - SHA-256 cryptographic hash implementation
- **[`crc32`](doc/crc32.md)** - CRC-32 checksum implementation
- **[`hmac`](doc/hmac.md)** - Header-only HMAC implementation based on hash providers
- **[windigisign](include/windigisign.hpp)** - Windows file signature verification and signer public-key fingerprints
- **[`logt`](doc/logt.md)** - High-performance asynchronous logging
- **[`logc`](doc/logc.md)** - Colored console output for logt
- **`indexer`** - Data indexing and search utilities
- **[`regexfilter`](doc/regexfilter.md)** - Regex-based blacklist/whitelist filtering
- **[atxsort.hpp](include/atxsort.hpp)** - Sorting algorithms in `scl2::sort`
- **[`ini`](doc/ini.md)** - INI configuration parser and writer
- **[`json`](doc/json.md)** - JSON parsing, manipulation and serialization (early development)
- **[`yaml`](doc/yaml.md)** - YAML 1.2 parser with streaming support (early development)
- **[`toml`](doc/toml.md)** - TOML parser and serializer (early development)
- **[`memory_limits`](doc/memory_limits.md)** - Optional limits for parsing, decompression and network buffering
- **[`json2`](doc/json2.md)** - Lossless JSON: the source text is kept, so an edited file writes back unchanged (early development)
- **[`settings`](doc/settings.md)** - An application's settings bound to one file: nested keys, typed getters, JSON / TOML / INI / xkeydb behind one object
- **[`encoding`](doc/encoding.md)** - The encoding boundary: UTF-8 inside, conversion at the edges (paths, code pages, byte order marks, the console)
- **[filesystem](doc/abstractfs_catalog.md)** - List native directories and query Windows NTFS indexes with `list_directory()`
- **[abstractfs](doc/abstractfs_catalog.md)** - Virtual directories with shared file references and `.afs` snapshots. Use `abstractfs_json` for JSON import and export.
- **[`resourced`](doc/resourced.md)** - Named resources resolved through layered sources (a blob in the binary, a pack file, a directory of loose files), zero-copy views over a blob already in memory, and bytes into window icons on Windows
- **`platform`** - Cross-platform utilities and abstractions
- **[`process`](doc/process.md)** - Child process management with pipe-based stdio (QProcess-inspired)
- **[network](doc/network.md)** - Addresses, DNS, TCP and UDP
- **[network_http](doc/http.md)** - HTTP client and server, with file transfers through `network_io`
- **[network_ws](doc/ws.md)** - WebSocket client for text and binary messages
- **[`unixsocket`](doc/unixsocket.md)** - Local (AF_UNIX) sockets, POSIX only
- **[`pipe`](doc/pipe.md)** - Named pipes: one server, many clients, Windows only
- **[`serial`](doc/serial.md)** - Serial ports as a stream: line settings, timeouts, modem lines, Windows and POSIX
- **`xml`** - XML parsing and serialization library (in development) (Warning: Though the module is basically functional, some functions are yet unsafe and cause crashes.)
- **[framing](doc/framing.md)** - Header-only delimiter framing for byte streams, including serial ports
- **[xml2](doc/xml2.md)** - XML parsing and editing with source preservation
- **[event](event/README.md)** - Optional event loops, queued signals and adapters for language changes and Windows pipes
- **[`bitmap`](doc/bitmap.md)** - Pixel bitmap container with drawing support (BMP I/O)
- **[`barcode`](doc/barcode.md)** - Linear barcode encoders (Code 39, Code 128, EAN-13 / UPC-A / EAN-8 with guard bars)
- **[`qrcode`](doc/qrcode.md)** - QR Code encoder (Reed-Solomon error correction)
- **[`png`](doc/png.md)** - PNG image codec (decode + encode) working on `bitmap<rgba8>`
- **[`xkeydb`](doc/xkeydb.md)** - File-backed key-value database (`variant` values, optional compression, integrity check and encryption)
- **[`compression`](doc/compression.md)** - Compression providers and algorithm identifiers, for choosing an algorithm at run time

## Deprecated Modules

- `eventloop` - Moved to separate project
- `tasker` - Sub-thread task manager (unmaintained)

## Installation

### 1. Clone the Repository
```bash
git clone https://github.com/Tianming-Wu/SharedCppLib2
cd SharedCppLib2
```

### 2. Build and Install

**For Debug:**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
cmake --install build
```

**For Release:**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build
```

> [!NOTE]
> On Windows, run in Administrator prompt or use `sudo` on Windows 11. The `--config` parameter is only needed for multi-configuration generators like Visual Studio.

### 3. Use in Your Project

**CMakeLists.txt:**
```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(your_target SharedCppLib2::basic)
```

Use the `SharedCppLib2::` prefix with the installed targets below. Target names are case-sensitive.

| Group | CMake targets |
| --- | --- |
| Core and utilities | `basic`, `api`, `abstract`, `arguments`, `bits`, `cache`, `condition`, `console`, `debug`, `engineering`, `exexception`, `indexer`, `multindex`, `orderedmap`, `percentage`, `platform`, `RAII`, `regexfilter`, `rerr`, `singleinst`, `structural_binding`, `typemask`, `types`, `undostack` |
| Text, logging and localization | `encoding`, `i18n`, `translation`, `logc`, `logh`, `logt` |
| Formats and storage | `base64`, `datauri`, `ini`, `json`, `json2`, `keydb`, `memory_limits`, `settings`, `toml`, `uri`, `xkeydb`, `xml`, `xml2`, `yaml` |
| Files and processes | `abstractfs`, `abstractfs_json`, `file`, `fileio`, `filesystem`, `perm`, `process`, `resourced` |
| Networking and I/O | `network`, `network_core`, `network_dns`, `network_http`, `network_io`, `network_tcp`, `network_udp`, `network_ws`, `pipe`, `serial`, `unixsocket` |
| Images and compression | `barcode`, `bitmap`, `compression`, `png`, `qrcode`, `zlib` |
| Hashes and encryption | `aes`, `crc32`, `hmac`, `sha1`, `sha256`, `sha512` |
| Windows only | `windigisign` |

The `pipe` API is Windows-only and `unixsocket` is POSIX-only. The optional [event subsystem](event/README.md) uses the `scl2event::` namespace.

### 4. Code Example
```cpp
#include <SharedCppLib2/stringlist.hpp>

int main(int argc, char** argv) {
    scl2::stringlist args(argc, argv);
    // Process command line arguments
    return 0;
}
```

### 5. HMAC Example (with SHA256 provider)

`hmac` is provider-agnostic. The sample below uses `sha256` as provider.

```cpp
#include <SharedCppLib2/hmac.hpp>
#include <SharedCppLib2/sha256.hpp>

scl2::bytearray key(std::string("secret-key"));
scl2::bytearray payload(std::string("binary-message"));

scl2::bytearray tag = scl2::hmac<scl2::sha256>::compute(payload, key);
```

For tag verification, use constant-time comparison:
- [constant_time_compare](doc/constant_time_compare.md)

Detailed documentation is available in header files as Doxygen comments.

## Known Issues
- May not compile on gcc / clang due to different template instantiation strategies, leading to compilation errors. Use MSVC when possible. The author will regularly test and attempt to fix these compilation issues.
- https implementation has been officially abandoned from mainstream, but http integration interface is reserved. There may be OpenSSL compatible integration in the future, split into a separate project.

**Full Changelog**: [CHANGELOG.md](CHANGELOG.md)


### Some comments left by Dev:
Microsoft is doing a bad job at there api (windows.h explicitly). 

It contains SO MANY macros that pollute the global namespace. Some of them can not even work with the C++ standard.

In development, if you are using VSCode for example, be careful when some of your code turned blue, which probably indicates that some macro is messing with your code.

I have no idea how to fix these. I tried to re-package some of the windows.h content in a more modern, standard and namespace nested way in another project, but it is just too much work and it is almost impossible to cover all the use cases.

If you are developing something on Windows, espeacially some shared modules, I recommend that you avoid including windows.h in any of your header files. Only include them in the .cpp files.

And always define `NOMINMAX` and `WIN32_LEAN_AND_MEAN` before including windows.h, to reduce the pollution. If some names are really unusable, like Process32First and Process32Next that somehow Microsoft developers completely covered the ANSI version, you can just `#undef` them.

Note that it would ALWAYS be a good habit of using A and W suffix version of Windows API. I think the macros defined in windows.h is completely for compatibility with old codes (which is a main goal for them). But it has nothing good with modern C++ code. So just use the A and W version directly, and you can avoid a lot of problems.

I added some warnings in the code. You can experience some of my fixes in the `platform_windows` module. They are hardly enough, so add your thing if you also finds something.