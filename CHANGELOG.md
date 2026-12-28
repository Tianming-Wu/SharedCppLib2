# Changelog

See [release.md](doc/release.md) for the releasing standards.

## [Unreleased]
- Added [translation](doc/translation.md) with independent translators, deferred arguments, embedded UTF-8 `.lang` catalogs and optional ResourcePack loading. The existing JSON i18n API is unchanged.
- Added per-name override protection to [resourced](doc/resourced.md). Rebuild consumers for the new manager and metadata layouts. Pack v1 stays unchanged. All readers now reject duplicate names and invalid extents. File reads reject short payloads, and resgen sorts paths and diagnoses constant collisions.
- Added [directory listings](doc/abstractfs_catalog.md) for native paths, NTFS indexes and a virtual catalog with shared file references. Added versioned `.afs` snapshots through bytearray and optional JSON import/export via abstractfs_json.
- Integrated [SCL2EventSubsystem](event/README.md) as optional `event/` sources with thread-affine delivery, language notifications and Windows pipe readiness. Build with `SCL2_BUILD_EVENT=ON` or configure `event/` alone. Removed the global `SCL2_EVENT_SUBSYSTEM` variant and `scl2mode.hpp`. Rebuild consumers against the ordinary library.
- Added overlapping argument groups, handle-based dependencies and conditional rules checked against converted values before assignment.
- Breaking change in [arguments](doc/arguments.md). Declare parameters before parsing and move `argc, argv` to `parse()`. Typed handles support both external and parser-owned values. Added positional arguments, nested commands, generated help and structured diagnostics.
- Added opt-in [memory limits](doc/memory_limits.md) for JSON, JSON2, TOML, XML2, PNG, zlib and XKeyDB, plus limits for HTTP servers and delimiter framing. Rebuild consumers because the layout of several classes changed.
- Fixed repeated JSON2 index sorting during semantic parsing. HTTP now releases incomplete requests on disconnect and retries partial writes.
- Decode zlib streams incrementally and enforce PNG scanline lengths during inflation. Fixed alignment when switching from fixed to stored blocks. Decoding rejects preset dictionaries and trailing bytes.
- New: `windigisign` — verify Windows file signatures with `validate_file()` and obtain the trusted primary signer’s SHA-256 public-key fingerprint (DER SubjectPublicKeyInfo) with `verified_publisher()`. Unsigned, untrusted or unreadable files return no fingerprint.
- Fixed message loss on both ends of Windows named pipes when an immediate read returns ERROR_MORE_DATA for a message larger than the read buffer.
- Fixed Windows named-pipe listener readiness when a client connects before the overlapped connect begins. A replacement listener that fails to start now reports itself inactive.
- Added delimiter-based message framing for byte streams. A framer can consume chunks directly or read from a stream such as `serial` through `framing::poll()`. Removed the legacy `pipeline.hpp` command-output splitter.
- Documented standard support and limitations in the JSON, JSON2, TOML, XML and XML2 headers.
- Fixed TOML floating-point parsing on Android NDK builds that lack floating-point `std::from_chars`.
- Documented YAML syntax support and reserved parser flags in `yaml.hpp`. Qualified the return type of `yaml::value::type()` for compiler compatibility.
- Added `scl2::Direction` for horizontal and vertical axes and the four cardinal directions.
- Defined the pipe library's variant marker for non-MSVC linkers.
- Documented the Linux pipeline splitter and its line delimiters.
- Added an opt-in CTest suite for the library. Configure a standalone build with `-DBUILD_TESTING=ON` to build the tests, then run `ctest`. Tests are disabled by default.
- New: `barcode` — linear barcode encoders: Code 39, Code 128 and the EAN / UPC family (EAN-13, UPC-A, EAN-8) produce `bitmap_1c` through the same two levels as `qrcode` (`elements()` gives the modules as bar / space runs, `generate()` renders them with a module width, a height and a quiet zone); an element carries a guard flag, so the EAN marker bars are drawn taller than the data bars by `options::guard_extension` — the space the human-readable digits go in. The text itself is left to the caller, since the library has no font renderer.
- New: `settings` — an application's settings as one object bound to one file: keys are paths (`window/width`), `get<T>()` falls back to a default for a value that is missing or unreadable, and `set_default()` fills a key only when it holds nothing. The file is JSON, TOML, INI or an `xkeydb` database, chosen from its extension; JSON and TOML files keep their own text, so a save changes only what was edited, and `xkeydb` files can be encrypted.
- New: `serial` — one open serial port as a `scl2::basic_iostream`: line settings, read and write timeouts, modem lines, purge and break, with the Windows COMM API and POSIX termios behind one header that names no platform type.
- New: `serial::availablePorts()` and `serial::portExists()` — what the system reports, sorted naturally (`COM2` before `COM10`), and a look that does not claim the port.
- Fixed: `serial` — a read with a zero budget took about 15 ms on a CH340 through Windows, because the driver charges a round trip even for a read that cannot take anything; a read with nothing queued and no budget left now answers at once.
- New: `settings` stores a registered enumeration by name — a value of a `scl2_strenum` / `scl2_bitstrenum` type is written as `"Automatic"` instead of `3`, so a config file stays readable, while `xkeydb` keeps the number because that file is for the program rather than for a reader. A value the table has no name for stays a number.
- New: `settings_key::as_strenum<E>()` / `as_bitstrenum<E>()`, and `scl2::strenum_registered` / `scl2::bitstrenum_registered` in `enum` — a settings value is read by the name it holds, by the number behind it, or from numeric text; `as<T>()` and `settings::get<T>()` now read names too, and `as_enum<T>()` covers the enumerations that have no table.
- Fixed: a UDP socket's `receiveFrom()` without a timeout blocked for ever instead of taking only what had already arrived; zero now polls, and a negative timeout waits without a limit.
- New: `network::ws::client` — a WebSocket client: opening handshake, text and binary messages, fragmentation and control frames handled inside, and `wss` through any transport that implements the shared stream interface.
- Fixed: network HTTP and WebSocket reads are bounded, HTTP framing headers are validated without regard to header-name case, and closed TCP clients are reclaimed.
- Fixed: blank and comment-only YAML lines no longer pop indentation scopes, preserving nested mappings and sequences.
- Fixed: `pipe` — `permission_preset::SameSID` had no descriptor of its own and fell back to the process default; it now builds a DACL for the current user's SID, and a descriptor that cannot be built makes `start()` fail with the reason kept in `lastError()` instead of using the default.
- New: `pipe::server::setLocalOnly()` / `localOnly()` — `PIPE_REJECT_REMOTE_CLIENTS` on the first instance and on every instance created for later connections; `lastError()` reports why the last `start()` failed.
- Changed: the libraries install under `lib/scl2`, so one prefix keeps a directory per project; the package files stay in `lib/cmake/SharedCppLib2` and the exported targets follow the new location.
- New: `SCL2_EVENT_SUBSYSTEM`, a CMake option that builds a second variant of the same sources for SCL2EventSubsystem — it installs to `lib/event` and exports as `scl2eventScl2Targets`, and `scl2mode.hpp` makes the two variants refuse to link together.
- Fixed: `ini` — `getValueAsApiType()` and `setValue()` for a type with generic serialization did not compile.

### v3.9.1
- New: `variant::make_array()` and `variant::make_object()` — a default `variant` is null, so an empty array or object could only be written by naming the container type. Both also take an initializer list to fill what they make, and a repeated key keeps its last value.
- Changed: `logh` is header-only — the header can be included wherever a log call is written, and `LOGH_IMPLEMENTATION` in exactly one source file is gone.
- New: `logh` writes to the console and to one file at the same time — `setFileOutput()` opens the file in append mode, `setConsoleOutput(false)` silences the console, where before the module could only do one of the two. A file that will not open answers `false` and says why through `setErrorHandler()` (stderr by default) instead of throwing, and the file that is already open keeps being written to.
- New: `logh::debug()` and the `logh_debug` / `logh_info` / `logh_warn` / `logh_error` / `logh_fatal` macros; a line reads `[INFO] [2026-10-21 16:00:00] message`.
- New: `LOGH_AUTOSIGNATURE` — the `logh_*` macros add the name of the function the call sits in, cut out of the signature string the compiler already prints, so the line reads `[INFO] [2026-10-21 16:00:00] [Cls::method] message` without the caller writing the name.
- Changed: `LOGH_DISABLE` replaces `LOGH_DISCARD`, and the `logh_*` macros expand to nothing instead of disappearing, so the calls and the arguments they were handed compile away in a release build.
- Removed: `logh` — the conditional macros `LOGHC_*` / `LOGH_CONDITIONAL`, which compiled a call out by defining a macro of their own, and `logh::setChannel()` / `logh_out`, which `setFileOutput()` and `setConsoleOutput()` replace.
- Changed: `logh` reports a format string that does not match its arguments inside the line it was writing (`<format error: …>`), and a log call never throws — a line that cannot be formatted, or cannot be built at all, is reported in place or dropped.
- Fixed: `logt` — `scl2::function_name()`, which `LOGT_AUTO` names its logger after, returned the whole signature for a function that takes no arguments: under `__PRETTY_FUNCTION__`, `void f()` and `int f() const` came back as themselves instead of `f`. An empty pair of parentheses is skipped only when it belongs to `operator ()`.
- Fixed: `logh` — `LOGH_AUTOSIGNATURE` printed the whole signature for `operator<`, `operator<=` and `operator<<`, and kept the calling convention in front of the name. An anonymous namespace is part of the name as the compiler spells it: `` `anonymous-namespace'::helper `` on MSVC, `{anonymous}::helper` on GCC / Clang.
- Fixed: `logt` — the same two cases in `scl2::function_name()`: operators whose spelling contains `<`, and the calling convention in front of the name.

### v3.9.0
- Fixed: `bytearray` rejects truncated strings and invalid lengths instead of reading beyond its data; reading an empty contiguous container no longer misaligns the next value.
- Fixed: `http` preserves embedded null bytes in request and response bodies, handles `Content-Length` without regard to header-name case, and rejects invalid lengths.
- Fixed: `RAII` is usable as a move-only resource guard with a custom deleter; `RAII_HANDLE` closes its owned Windows handle. Access the resource through `get()` instead of an implicit conversion, or relinquish ownership with `release()`.
- Changed: CMake 3.20 is now required, and linking the library's CMake targets carries the C++23 requirement to consuming projects.
- New: `platform::user_config_dir()` and `platform::system_config_dir()` — where one user's settings live (`$XDG_CONFIG_HOME` when it is absolute, else `~/.config`, or `%APPDATA%`) and where the machine's live (`/etc`, or `%PROGRAMDATA%`). Neither creates the directory, and both answer an empty path when the system names none.
- Fixed: `logt` — `LogLevel::Quiet` was the lowest level instead of the highest, so a filter of `Quiet` kept everything: `setFilterLevel(LogLevel::Quiet)` logged as much as `Debug` did, and so did a per-channel one. It sits above every level now, which is what "log nothing" has to mean for a filter that keeps what is at or above it.
- Fixed: `logt` — the console (channel 0) ignored the filter completely, and `setChannelFilter()` refused channel 0. The console follows the global filter now, and can be given a filter of its own: `setChannelFilter(0, LogLevel::Quiet)` keeps the terminal quiet while the files keep recording.
- New: `logt::flush()` — waits until everything handed over so far has been written, without stopping the logger. A record that has been written is already flushed to its file, so the queue is the only place one can still be lost; call it from a crash handler, or before an `abort()` path.
- Changed: `logt` drains itself on the ordinary way out — it registers a `std::atexit()` handler when its worker starts, so a normal return from `main()` and `std::exit()` flush the queue and close the files without a `shutdown()` call or a `logt_guard`, and without the `std::terminate()` that a forgotten `shutdown()` used to end the program with. Nothing runs on `abort()` / `std::terminate()` / `ExitProcess()` / `TerminateProcess()`; `flush()` is the answer there.
- Fixed: `logt` — a message logged after `shutdown()` sat in the queue for ever; it is dropped now, since the worker that would have written it is gone.
- New: `ordered_map::operator==` / `operator!=` — two maps are equal when they hold the same keys with equal values, whatever order they are in (the meaning `std::map` gives `==`). It also unblocks anything that keeps a map inside a `std::variant`, which could not be compared at all before, and it asks no `operator==` of the key type.
- New: `resourced` — a resource is a named blob of bytes, and this module answers where it comes from. Sources are layered: a pack held in memory, a pack file, a directory of loose files, each mounted under a name, and the later mount answers first, so an override can be mounted over what the program shipped with. A failed lookup says nothing was found; `info()` says which source would have answered and how it keeps its bytes.
- New: `resourced` reads a pack that is already in memory without copying it — `ResourceView::parse()` hands out a view into the blob, so a resource embedded in the binary, or appended to the executable, is used where it lies. `ResourcePack` builds the container, and reads it back from bytes or from a stream. A pack left in a file is mounted from its directory alone, so a pack larger than memory works as long as a single resource fits.
- New: `scl2_add_resources()`, a CMake function the package provides, turns a resource directory into a pack inside a binary and writes the resource names out as constants, so a mistyped name fails to compile. `resgen --pack` writes the same pack to a file instead, for the resources a release ships separately.
- New: `resourced` has a default registry — `scl2::ResourceManager` registers the instance a program constructs, and the calls on it are what reach that registry, so a resource can be asked for from anywhere without passing a manager down. `scl2::res` is the short spelling, and asking before a manager exists says so instead of coming back empty.
- New: `resourced` turns bytes into a window icon on Windows — `to_hicon()` and `set_window_icon()` need no `rc` file and no resource section, so an icon can come from an embedded blob, a pack or a loose file rather than only from the executable's own resource section. The icon Explorer shows for the `.exe` itself still requires a resource compiler.
- Removed: the `filepack` module. Its container is `scl2::ResourcePack` in `resourced` now, with a different file format — a pack written by `filepack` is not readable.
- New: `bytearray_view` is built from constants the way `std::string_view` is — a `std::byte[N]`, a `std::array` or a `std::vector` held in an lvalue, a `std::span`, or a string literal, whose bytes come from its array extent: the terminating null is dropped and an embedded null is kept, so `bytearray_view("a\0b").size()` is 3. There is no `const char*` overload, because a pointer on its own carries no length and searching for a null would cut binary data short. `bytearray` gains the matching pair, `explicit bytearray(bytearray_view)` and an equally explicit literal form, and `bytes<N>` is gone: it was a fixed-size byte block carrying its own size, unused, and covered by `std::array` and `std::span`.
- New: `bytearray_view::subview()` — a slice of a view that still points at the same bytes, with `count` cut down to what is left and `pos` past the end throwing `std::out_of_range`. `bytearray_view::npos` is the count that means "to the end", which is also what `subarr()` defaults to, and `subarr()` keeps its copying meaning.
- Fixed: `logt` — `LOGT_FUNCTION` tested `#ifdef _MSVC`, which is never defined (the MSVC macro is `_MSC_VER`), so it chose `__PRETTY_FUNCTION__`, which MSVC does not have: `LOGT_AUTO` could not compile there at all. The test is `_MSC_VER` now, with `__GNUC__` / `__clang__` for `__PRETTY_FUNCTION__` and `__func__` as the last resort.
- New: `logt` — `LOGT_AUTO` names its signature after the function it sits in, and `scl2::function_name()` cuts that name out of the signature string: `Cls::method`, `Cls::method<int>`, `Cls::operator ()`. `logt_sig` takes its name as a `std::string_view` rather than a `std::string`.
- Changed: the stream query `readyRead()` is `readable()` now — same meaning (data, or the end of the stream), under a name that leaves `readyRead` to the signal that wants it. `process`'s `readyReadStandardOutput()` / `readyReadStandardError()` are `readableStandardOutput()` / `readableStandardError()`, and `waitForReadyRead()` keeps its name.

### v3.8.0
- New: `orderedmap` — an order-preserving key-value container, `scl2::ordered_map<Key, Value, Compare>`. Iteration follows the insertion order while lookup and erase stay as cheap as `std::map`'s, and `sorted_begin` / `sorted_end` walk the key order instead. It also builds as C++17.
- Fixed: `bytearray` could not dump or load several kinds of container it should have handled — `std::string`, `std::wstring`, trivially copyable containers, element-wise containers and `std::pair` all work now.
- Fixed: `network` — name resolution answers with every address of both families, IPv6 works, `connect()` takes host names as well as IPv4 and IPv6 literals, `tcp::client` says why a connection failed, `ping()` works, and `http` exposes its timeouts separately.
- Fixed: `process` no longer opens a console window for a child of a windowless process.
- New: `json2` — a lossless JSON module next to `json`: a document that is parsed, edited and written back differs only where it was changed, and `fidelity::semantic` keeps the values only. Members keep document order, lookup is by key, JSON Pointer and the `json`-shaped accessors are there, and the regenerated text uses the layout `json` writes by default.
- New: `fileio` can replace a file in one step — `writeFileAtomic()` writes through a temporary file and `replaceFile()` moves it into place, so a reader sees either the whole old file or the whole new one, and an interrupted run leaves the old file behind.
- Fixed: `fileio::readAndLoad()` never compiled.
- Fixed: `json` refused a byte order mark, and refused a document whose root value was preceded by whitespace; a file written by Notepad, Visual Studio or PowerShell's `Out-File` did not parse.

- Fixed: `json` lost precision when writing doubles — `1e-10` came back as `0.000000` — and a double that held a whole number came back as an integer.
- Fixed: `bytearray`'s `gdump` for `std::string` / `std::wstring` could not be used from more than one translation unit; linking reported duplicate symbols.
- Fixed: `pipe` left an operation running after cancelling it and released the buffer and the `OVERLAPPED` that operation was still using, and it passed `nullptr` where a handle opened for overlapped I/O requires an `OVERLAPPED` of its own.
- New: `encoding` — the encoding boundary in one place. `path_to_utf8()` for a path on its way to a person, a log or an error message, `from_codepage()` / `to_codepage()` / `from_ansi()` / `to_ansi()` for text that is not UTF-8, and `is_valid_utf8()` to ask before converting. The rule the library always followed is now written down in `doc/encoding.md`: text inside is UTF-8, conversion happens at the edges, and an invalid sequence becomes `U+FFFD`.
- New: `scl2::strip_bom()` in `string` — a leading byte order mark off a string, for files that begin with one because something wrote them that way.
- New: `platform::windows::enable_utf8_console()` and `restore_console_code_pages()` in `platform` — put the console in UTF-8 so non-ASCII output is text instead of mojibake, and put the code pages back on the way out.
- New: `toml` keeps the file it read. `fidelity::raw` (the default) keeps comments, blank lines, the order of the members, the line endings and the spelling of every value, so editing one setting rewrites one line and leaves the rest — comments included — as it was; `fidelity::semantic` keeps the values only. A table is `scl2::ordered_map` now, so members are looked up by key and written in the order of the file.
- Changed: `toml` writes members in the order of the file rather than in key order, and an array of inline tables (`points = [{ x = 1 }]`) stays on its line instead of becoming `[[points]]` blocks. A `toml_value` can still be built from a `std::map`.
- New: `toml_value::set_raw()` / `set_comment()` / `set_lead()` and `toml::set_epilog()` state the text to write for a value that was built by hand.
- Fixed: `toml` lost the quoting of a key that needs it (`"a.b" = 1` came back as the dotted key `a.b`), wrote a double with seventeen digits (`0.1` came back as `0.10000000000000001`) when the value came from code, and refused a trailing comma in an array or an inline table.
### v3.7.0
- Fixed: `json` wrote strings and object keys escaped twice — a backslash, quote or tab came back changed, and every read-write round added another layer of escaping.
- Fixed: `json` skipped one byte after each multi-byte character when `escapeNonAscii` was on; `\uXXXX` surrogate pairs are now combined when parsing.
- Fixed: `json` and `str_to_wstr` / `wstr_to_str` truncated non-ASCII text on non-Windows builds. Invalid UTF-8 now becomes `U+FFFD` instead of being passed through.

### v3.6.0
- New: `scl2::pipe` in `pipe` — Windows named pipes: a server with a client limit and a choice of security descriptor, one handle per connection, message mode, and a clean report when a connection breaks. On POSIX the header defines nothing and says so.
- New: `unixsocket` — local AF_UNIX sockets, POSIX only.
- New: `scl2::xkeydb` in `xkeydb` — a key-value database that lives in one file; the values are `scl2::variant`. The payload can be compressed, checked (crc32 / sha256 / hmac-sha256) and encrypted (AES-CBC-128/256), and the choice is recorded in the file. Integrity is separate from encryption: `lock(secret, cipher_algo::none)` authenticates without hiding the data. Saves are atomic.
- New: `compression` — a named compression algorithm and a provider that pairs a compressor with its decompressor, so a file can record which algorithm it used instead of fixing one at compile time; applications can register their own.
- New: `scl2::zlib` in `zlib` — a self-contained DEFLATE / zlib (RFC 1950) codec.
- New: `xml2` — a lossless XML module.
- New: `perm` — Windows elevation (SID / token queries, `ShellExecuteEx`); the module is part of the build now.
- New: `png` — a PNG codec on top of `bitmap`.
- New: `bytearray::wipe()` and `secure_bytearray`, a bytearray that erases its contents when it is destroyed.
- New: `fileio` can push what it wrote out to the disk (`flushFile()`, and a `flush` argument on `writeFile()` / `writeAs()`); `readFileRange()` reads a range of bytes.
- New: `variant` type-specific interface and `load` / `dump` serialization; `value::assign_to(T&)` in `json` / `yaml` / `toml`.
- New: `i18n::set_lang_folder()` and the CMake helper `i18n_copy_lang()` for deploying translation files.
- New: `platform::TranslateErrorW()` / `TranslateLastErrorW()`; `bitmap::row()` / `data()`; the `bytearray` helpers `rp_guard()` / `randomarray()`.
- New: the `api` compression / decompression protocol (`compress` / `decompress` and their streamed variants).
- Changed: `process` is usable — it is a `scl2::basic_iostream`, channels can be torn off, and the Unix side exists (not verified on real hardware yet).
- Changed: `logt` converts wide strings with the library's own UTF-8 conversion; `std::wstring_convert` / `codecvt_utf8` are deprecated in C++17 and removed in C++26.
- Fixed: the `bytearray::fromBase64` tail block length; the missing return in `variant`'s `load()`; the defaulted assignment of `network`'s server client handler; HTTP chunked transfer-encoding decoding.
- Removed: the unused `html` module, and `doc/migrate.md`.

### v3.5.0
- New: `scl2::toml` in `toml` — a TOML parser/serializer. A document is always a table of key/value pairs; values can be string / integer / floating / boolean / date-time / array / table (no null). Supports dotted keys, `[table]` / `[[array-of-tables]]` headers, arrays, inline tables (incl. multi-line), basic/literal strings (incl. multi-line), comments, and verbatim date-times. Verified against Minecraft `META-INF/neoforge.mods.toml`.

### v3.4.0
- New: `scl2::variant` in `basic` — a QVariant-like dynamic value wrapping `std::variant`, with automatic conversion between numeric / string / bool (`as_xxx`, `as<T>()`), `fromString()` parsing, and `to_bytearray()` serialization via bytearray helpers.
- New: `network::io` in `network_io` — HTTP file transfer helpers `download()`/`download_file()`/`upload()`/`upload_file()` built on the HTTP client and bytearray (http only; https via the SCL2Ext openssl integration).
- Changed: `stream` classes moved into `scl2` and renamed — `v_sclstream`→`scl2::virtual_stream`, `basic_sclistream`→`scl2::basic_istream`, `basic_sclostream`→`scl2::basic_ostream`, `basic_sclstream`→`scl2::basic_iostream`, `transport_interface`→`scl2::transport_interface`; the `stream` module was merged into `basic` (was a separate `stream` target).

### v3.3.0
- New: `bitmap<Pixel>` pixel-templated bitmap; `bitmap<bool>` (alias `bitmap_1c`) 1-bit packed monochrome with BMP I/O (`toBmp`/`fromBmp`), configurable row alignment, scaling, and `fit_into` (`Stretch::Fill/Cover/Contain/Center/Tile`).
- New: `drawer<Pixel>` rasterization with `pen`/`brush`, pixel blending (`blend_at`), and anti-aliased line/circle (`draw_line_aa`/`draw_circle_aa`); 1-bit drawing stays hard-edge.
- New: `color::blend()`/`operator+`, free `blend()`, and compact 4-byte `rgba8` storage pixel.
- New: QR code encoder (`scl2::qrcode`, v1–v40) with Reed-Solomon error correction (`scl2::xmath`).
- New: `transport_interface` in `stream` — connectable stream abstraction for protocol layers.
- New: `bytearray` bit-level shift/rotate/take operations (`bitShiftLeft/Right`, `bitRotateLeft/Right`, `bitTakeLeft/Right`).
- New: `bitenum_checkvalue` flag test helper in `enum`.
- New: `Stretch` enum in `scldefs`.
- Changed: `arguments` migrated from `std` to `scl2` namespace — use `scl2::arguments`/`scl2::warguments`.
- Fixed: `typemask::to_handle` int-to-pointer cast (reinterpret_cast) + `<cstdint>`; `platform` defines `NOMINMAX` and uses `get_env()` for PATH lookup (C4996).
- Fixed: removed duplicate `operator&=` from the enum bitop macro.

### v3.2.0
- New: `xstring` — multi-type string variant with automatic conversion between ansi, wide, and UTF types. Passthrough operations (`substr`, `find`, `contains`, etc.) work regardless of stored type. Added to `basic`.
- New: `scl2::str_to_wstr()` / `scl2::wstr_to_str()` — UTF-8 ↔ wide string conversion utilities in the `string` module.
- New: Permission module (`perm`) — cross-platform privilege checking (`isElevated`, `isSystem`, `elevatable`) and elevation (`elevate`) for Windows, Linux, and Android.
- Changed: Renamed `hpalgo` → `symalgo`, `hpint` → `symmath`.
- Changed: `json` now uses `std::filesystem::path` for `fromFile`/`toFile`.
- New: `json` wstring compatibility, plus `erase()`, `contains()`, `empty()`, `front()`, `back()`, `pop_back()`.

### v3.1.2
- Fixed: Linux (GCC/Clang) cross-compilation compatibility — missing includes, template instantiation ordering, platform guards, `add_subdirectory` header propagation.
- Fixed: `ipv6::valid()` implemented; `network_tcp` now links `stream` dependency; DNS/network init wrapped with `OS_WINDOWS` guards.

### v3.1.1
- Fixed: `fileio` callback type mismatch (`int` → `file_timestamp`).
- New: Added `fileio`, `file`, `filepack`, `uri` build targets.

### v3.1.0
- New: `scl2::basic_string` (alias `scl2::string`, `scl2::wstring`) — `std::string` subclass with `split()`, `xsplit()`, `exsplit()` convenience wrappers returning `stringlist`.

### v3.0.0
- Removed: Deprecated modules `variant`, `logd`, `logf` removed from the library and install targets.
- Changed: `std::stringlist`, `std::wstringlist`, `std::bytearray`, `std::bytearray_view` migrated from `std` namespace to `scl2` namespace. Update your code to use `scl2::stringlist` etc.
- Changed: `Base64` module renamed to `base64` and merged into `basic`; `base64` is now an INTERFACE target redirecting to `basic`.
- Changed: `bytearray` redesigned with private inheritance, integrated read/write cursors, and unified `append`/`insert` templates. `bytearray_view` simplified to a non-owning span (like `string_view`). String/container storage now uses `uint32_t` lengths.
- New: `fits<T>()`, `to<T>()`, `getref<T>()`, `readRawString()`, `readRawWString()`, `insertRawString()`, `insertRawWString()`.
- Removed from bytearray: `peek()` series, old cursor-based `bytearray_view`, `addString`/`addWString` (use `append(string)`), `appendSize()` (use `append<T>`), `convert_to()` (use `to<T>()`).
- Fixed: `exsplit` now correctly handles same-character open/close pairs (e.g. `"..."` quoting), and `remove_binding=true` no longer causes an infinite loop.

### v2.2.4
- New: YAML module now supports anchors (`&`) and aliases (`*`) — `is_alias()`, `alias_name()`, `resolve()` for alias following, `_anchors` table for anchor registration, and alias-aware exporter output.
- Changed: YAML `features::anchors` now defaults to `true`.

### v2.2.3
- New: XML module now supports CDATA sections (`<![CDATA[...]]>`) — parse and serialize as text nodes.
- New: XML module now supports Processing Instructions (`<?target data?>`) — new `Type::ProcessingInstruction` node type with `create_processing_instruction()`, `pi_target()`, `pi_data()` accessors, and `processing_instructions()` generator.
- New: XML module now supports `xml:space="preserve"` attribute with inheritance — controls whitespace trimming on text content; `xml:space="default"` overrides back to trimming.
- New: XML module is now standalone (`[SCL_STANDALONE_MODULE]`) — expanded `enable_copy_move` and `scl2_enum_bitop` macros to remove `basics.hpp` and `enum.hpp` dependencies; removed `bytearray`/`stringlist` forward declarations and `payload()` method. Only depends on standard library.
- New: Added `doc/xml.md` — dedicated documentation file replacing the inline theory block in the header.
- New: Added `Type` enum (`Element`, `Text`, `Comment`, `ProcessingInstruction`) with `is_element()`, `is_text()`, `is_comment()`, `is_processing_instruction()` helpers.
- New: Added `elements()`, `comments()`, `processing_instructions()` generator functions for filtered child iteration.
- New: Added `create_comment()`, `create_text()`, `create_processing_instruction()` static factory methods.
- Changed: `deserialize()` now accepts `preserve_whitespace` parameter.
- Changed: Header comment now references W3C XML 1.0 (Fifth Edition) specification.
- Fix: XML self-closing tag serialization used `&&` instead of `||` — nodes with children but no attributes/text were incorrectly serialized as self-closing.
- Fix: XML attribute parsing didn't handle `/` in self-closing tags — `/` was treated as an attribute name.
- Fix: XML name extraction included `<` character due to using `tag_start` instead of `tag_start + 1`.
- Build: `cpp_generation` set to `cxx23` (requires `<generator>`).

### v2.2.2
- New: `condition_parser` module extracted from `condition.cpp` into separate `condition_parser.hpp`/`.cpp` with template-based `ConditionParser<Tokenizer_Type>` supporting `DefaultTokenizer` (prefix `!` NOT, `&|^` operators, `->`/`<-` implication) and `NormalTokenizer` (postfix `'` NOT, word-style bool literals).
- New: `condition_node::parseNormal()` for parsing expressions in "normal" format.
- New: Added `condition_parser_inst.cpp` with explicit template instantiations.
- Fix: `bytearray_view::read<T>()` for trivially copyable types was missing `cursor += sizeof(_T)` — acted as `peek()` instead of `read()`.
- Fix: Implication evaluation in `logical.hpp` — corrected `Imply_Left`/`Imply_Right` return values; fixed operator mapping (`->` now maps to `Imply_Left` as expected).
- Fix: Postfix NOT (`A'`) support added in `NormalTokenizer` parse logic.
- Fix: `condition_parser` postfix NOT handling — moved from `parsePrimary()` to proper tokenizer-level support.
- Build: `condition_parser.cpp` explicit instantiations moved from `.cpp` to `condition_parser_inst.cpp`.

### v2.2.1
- New: Streaming API for SHA256 — added `stream_type` inner class for incremental hashing with `update()`/`digest()` pattern.
- New: Streaming API for AES — added `stream_type` inner classes for `aes_ecb<KeyBits>` and `aes_cbc<KeyBits>` with `update()`/`finalize()`.
- New: Encryption API concepts (`encryption_api.hpp`) — `has_streamed_encryption`, `encrypt_stream<T>()`, `decrypt_stream<T>()`.
- New: Hashing API concepts (`hash_api.hpp`) — `has_streamed_hash`, `hash_stream<T>()`.
- New: `generic_buffer_size<T>()` helper in `apibase.hpp`.
- New: Added `scl2::tri_state` struct (replaced `enum class`).
- New: API reference documentation (`doc/api_reference.md`) in English and Chinese.
- Changed: `scl2::sha256` stream interface refined with `result_size`/`block_size` constants.
- Build: Bumped version to 2.2.1.

### v2.1.5
- New: AES-128/192/256 encryption module (`aes.hpp`/`aes.cpp`) — template-based `aes_ecb<KeyBits>` and `aes_cbc<KeyBits>` with ECB/CBC modes, PKCS7 padding, static and instance API, FIPS-197 test vectors.
- New: AES module documentation (`doc/aes.md`) with IV handling examples.
- Build: Added `aes` library target to CMake.

### v2.1.4
- Fix: `logc` updated to use new color type system; `LogLevel` signedness corrected.
- Fix: Style string documentation examples corrected to use single-char attributes.

### v2.1.3
- New: `logt` per-channel filter support with `LogLevel::Inherit` — each channel can now have its own filter level, inheriting from parent by default.

### v2.1.2
- New: ANSI IO module (`ansiio.hpp`/`ansiio.cpp`) complete redesign — color type system with `text_style`, `style_to_sgr()`, `make_style()`, `compile_style()`, `apply_style()`, `hyperlink()`, `file_link()`, `web_link()`.
- New: Color type enhancements — `operator bool()`, constexpr fixes, builtin colors changed to `inline const` with `SCL2_NO_BUILTIN_COLORS` guard.
- New: Named colors module (`named_colors.hpp`, renamed from `color_library.hpp`) in `scl2::named_colors` namespace with 200+ CSS named colors.
- New: ANSI and color module documentation (`doc/ansi.md`, `doc/color.md`).
- Fix: `enum.hpp` logic issues resolved.
- Fix: JSON and YAML module improvements.
- Docs: Updated README with module links.

### v2.1.1
- New: YAML 1.2 parser with streaming support (`yaml.hpp`/`yaml.cpp`) — standalone module.
- New: JSON module improvements — parser fix, exporter fix, JSON Pointer (RFC 6901) support, format documentation.
- New: JSON standalone module header (`[SCL_STANDALONE_MODULE]`).
- New: filesystem module improvements, datauri module with compare support.
- New: `logt_guard` for graceful exit.
- New: Logical module rewrite and condition module enhancement — new `condition_simplifier` class using QM's method.
- New: Enum module improvements with class helper macros.
- New: Engineering suffixes (`_` prefix) to avoid compilation warnings.
- New: `secondaryCommand` support in arguments module.
- Fix: bytearray `append(bool)` handled as 4 bytes; string read/write cursor management.
- Fix: Base64 chunking issue.
- Build: Network module separated into individual targets; network core/dns/tcp/udp/http as separate import interfaces.
- Docs: Updated README, JSON docs, logt EN API guide synced with ZH docs.

### v1.22.7
- New: console module for better console output control, including several helper classes
- New: stream module for a unified io device handling.

### v1.22.6
- **IMPORTANT** Bug fix: bytearray constructor for trivially copyable types now correctly assigns data instead of inserting, preventing unintended resizing and data corruption. Also, size based constructor added.
- Note: If you need to store a size_t into bytearray, use the std::bytearray<size_t>( mysize ) or it will just create a bytearray with sizeof(size_t) bytes, which is not what you want. Or, create an empty one and use append(), which is guaranteed to work correctly.

### v1.22.5
- ///TODO: update changelog

### v1.21.0
- New: version.hpp for compile-time version information.
- Fix: Changed arguments behavior on argv[0] to be more reasonable. Now empty() ignores argv[0].
- Add: arguments now supports --help and --version specific tag.
- Chg: arguments now returns a boolean value indicating whether the option was found or using the default value.
- New: arguments now supports defining a primary command (first non-option argument).
- New: bytearray added appendContainer for storage of STL containers with supported element types.
- New: wstring-string conversion is now present in platform header.
- New: logt now supports steady-clock timestamps, and timestamp consturction is exposed now if you need to use it.
- New: platform now provides "find executable in path" function for easier executable searching.
- New: engeneering module (header-only) for easier engineering predefined type formatting.
- Fix: bytearray is now safer and more explicit about its behavior. Some functions may bahave differently than before.
- New: process module for easier process management. (still in development)
- Fix: logt formatting module is now working correctly. (It had a bug before that is not showing the corrent thread and function name)
- New: added SharedCppLib2 API Standard definition (api.hpp).
- New: abstract module for virtual path resource access, like abstract path.
- Dep: Some of the features in ansiio module are now marked as deprecated, since they are simply not working.
- New: ini module for simple INI file parsing and writing.
- New: xml module for xml parsing and writing. still in development.
- New: html module for html parsing and writing. still in development.
- New: uri library for URI parsing and building.
- New: network module for easier network programming.
- Chg: Base64 module is now using bytearray for binary side instead of string.

### v1.20.0
- New: arguments library with template-based type-safe parameter parsing.
- New: arguments supports integral, floating-point, enum, and custom deserializable types.
- Opt: arguments parsing simplified using std::from_chars (46% code reduction).
- Opt: arguments now defaults to space-separated values (--option value), equals syntax optional.

### v1.19.0
- New: bytearray_view for efficient serialization/deserialization with cursor management.
- New: UTF-16, UTF-32, and Base64 encoding/decoding support for bytearray.
- New: xtoEscapedString() with enhanced escape sequences (\n, \t, \r, etc).
- New: safeString methods (toSafeString/asSafeString) for length-prefixed string serialization.
- Opt: Improved enum bit operators with underlying_type_t and noexcept.
- Opt: Fixed logf timestamp functions to use cross-platform localtime_r/localtime_s.

### v1.18.3
- Upd: Add some new operations on bytearray, rotate/move and encoding support.

### v1.18.1
- Chg: add channel control to logt.

### v1.17.1
- Chg: stringlist now also provides wstringlist.
- Rmv: stringlist_split stream operator
- New: atxsort for multiple sorting requirements.

### v1.16.3
- New: logc for colorize logt output.
- Com: colorctl in ansiio. still working on it.
- Fix: logt corrected sequence for filter.

### v1.16.2
- Fix: logt now uses thread-safe localtime_s/localtime_r.
- Opt: migrate function bodies from logt.hpp to logt.cpp.

### v1.16.1
- New: logt for sub-threaded logging.

### v1.15.1
- New: regexfilter providing blacklist and whitelist.

### v1.14.2
- Fix: std::bytearray construction failed when parsing type "Any".

### v1.14.1
- New: insert and replace function for std::bytearray

### v1.13.1
- Fix: stream >> operator for std::bytearray is now more reasonable.
- New: add stream read functions for std::bytearray.

### v1.13.0
- Changed: std::color() to std::textcolor().
- Allow user to easily colorize string using a compressed syntax.

### v1.12.0
- New class indexer for convenient indexing

### v1.11.0
- Brand new `exsplit()` for command line parsing, now supports binding characters. 

### v1.10.1
- New "hpint.hpp" for regular high-precision calculation. (Not tested)
- New "hpalgo.hpp" for algorithms, and "hparray.hpp" for number arrays.

### v1.9.1
- stringlist::split now supports using stringlist as delims, in which case anything matched will be used.
- New "pipeline.hpp", now contains a fuction for splitting pipeline input into seperate lines.

### v1.9.0
- Introduce bytearray.
- Rewrite variant, corrected the typo.
- Supports cmake install

### v1.4.0
- Introduce tasker for threaded works.
- Modified Base64 to support more cases.

### v1.1.0
- Minor bug fixes

### v1.0.0
- Introduce ansiio for ANSI Featured output.

### v0.5.0
- Completed basic structures
- Introduce stringlist, sha256, logd, Base64
