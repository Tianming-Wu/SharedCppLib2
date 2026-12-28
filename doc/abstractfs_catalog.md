# One directory listing for three sources

Link `SharedCppLib2::filesystem` for native and NTFS listings or `SharedCppLib2::abstractfs` for a virtual catalog.
The catalog keeps virtual names separate from the physical locations and contents they refer to.

```cpp
#include <SharedCppLib2/abstractfs_catalog.hpp>

using scl2::filesystem::list_directory;
namespace fs = std::filesystem;

scl2::abstractfs::catalog photos;
photos.add("date/2026/a.jpg", fs::absolute("photos/a.jpg"));
if (auto photo = photos.resolve("date/2026/a.jpg"))
    photos.link("tag/travel/a.jpg", *photo);

auto native = list_directory("photos");
auto tagged = list_directory(photos, "tag/travel");

#ifdef OS_WINDOWS
// Given an existing ntfs_frn_index and a directory FRN from that index
auto children = list_directory(index, parent_frn);
#endif
```

Each call returns `directory_listing`, an expected vector of immediate children or an error code.
Items have a leaf name, a file type and an optional source-local ID. Order is unspecified.
Native listings report symlinks without following them. NTFS listings scan the current FRN index
once per call, report reparse points as unknown and return the child's FRN. Use the volume
iterator for bulk scans. Journal updates stay on the index.

Catalog keys are relative to the empty root. Absolute keys and dot components are rejected.
Parents are implicit. A file reference holds an absolute native path or inline bytes. Resolving
a link returns a shared handle that survives catalog moves and destruction. A native path refers
to its current content, so check for I/O errors when reading it. Resolution itself performs no I/O.
A directory, a missing entry and a zero-byte file have distinct results.

## Snapshots and interchange

Use `.afs` (`catalog::extension`) by convention. Save uses the path supplied. Link the optional
`SharedCppLib2::abstractfs_json` target for both formats. Use `to_json` and `from_json` for in-memory text.

```cpp
#include <SharedCppLib2/abstractfs_catalog.hpp>
#include <SharedCppLib2/abstractfs_json.hpp>

namespace afs = scl2::abstractfs;
afs::catalog library;
library.add("notes/a", scl2::bytearray("abc"));
library.link("recent/a", *library.resolve("notes/a"));

library.save("library.afs");
afs::catalog restored;
restored.load_file("library.afs");

scl2::bytearray bytes = restored.dump();
afs::catalog copy;
copy.load(bytes);

afs::save_json(copy, "library.afs.json");
auto imported = afs::load_json("library.afs.json", scl2::memory_limits::untrusted());
```

```json
{
  "format": "SCL2AFS",
  "version": 1,
  "files": [{"base64": "YWJj"}],
  "entries": [
    {"name": "notes/a", "file": 0},
    {"name": "recent/a", "file": 0}
  ]
}
```

IDs are zero-based positions in this snapshot. Shared handles retain their identity. Independent
files with identical content stay separate. Native targets use `{"path": "absolute native path"}`.
Their contents are never copied or opened during import, and paths do not track moves. Check
external references against your application's access rules before opening them. Inline bytes use
standard padded Base64 in JSON. Virtual paths use forward slashes and allow up to 128 components.

### AFS v1

Integers are little-endian. Text is a 32-bit byte count followed by UTF-8 without a terminator.

| Order | Fields |
|---|---|
| Header | Eight bytes `SCL2AFS\0`, 32-bit version 1, 64-bit body length, four CRC32 digest bytes over the body in the library's big-endian digest order |
| Body | 32-bit file count, 32-bit entry count |
| File records | One byte of kind, then native path text for 0 or a 64-bit length and raw bytes for 1 |
| Entries | Virtual path text, 32-bit file ID |

`load` consumes one snapshot at the current cursor and rolls back both cursor and catalog on failure.
`load_file` requires exactly one snapshot. Both formats reject dangling IDs, unused records,
duplicate paths and file/directory conflicts. Snapshots fit in memory. Pass `memory_limits::untrusted()`
to bound input, inline bytes, path depth and nodes. JSON limits also apply to the syntax tree.
Saving exclusively creates a sibling `.tmp`, flushes it and replaces the target. A pre-existing temporary
file is left in place and the save fails. CRC32 detects corruption without authenticating the sender.
