/*
    Watches directories and reports what changes in them.

    The operating system reports, the loop delivers: `changed` is emitted on the
    owning thread, once per reported change. Nothing is polled.

    Windows only for now. On other platforms this header defines nothing and says
    so through SCL2_DIRECTORY_WATCHER_SUPPORTED, so portable code can ask first.
*/

#pragma once

#if defined(_WIN32)
    #define SCL2_DIRECTORY_WATCHER_SUPPORTED 1
#else
    // Until the inotify and kqueue backends are written.
    #define SCL2_DIRECTORY_WATCHER_SUPPORTED 0
#endif


#if SCL2_DIRECTORY_WATCHER_SUPPORTED

#include "base.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <string_view>

namespace scl2::event {

namespace fs = std::filesystem;

/// What happened to a file.
enum class change_action {
    added,
    removed,
    modified,
    renamed,
};

/// One change reported by a directory_watcher.
struct change {
    fs::path path;          ///< the file the change is about
    change_action action;
    fs::path from;          ///< renamed: the name it had before, else empty
};

/// A watcher over one or more directories.
///
/// Watch and unwatch from the owning thread - before run(), or from a slot.
/// A batch that fits in the notification buffer is reported completely; when more
/// changes arrive than fit, that batch is dropped and watching continues.
class directory_watcher : public object {
public:
    explicit directory_watcher(object* parent = nullptr);
    ~directory_watcher() override;

    std::string_view friendlyName() const override { return "directory_watcher"; }
    std::string_view objectName() const override { return "directory_watcher"; }

    /// Starts watching `path`, and everything below it when `recursive` is set.
    /// @return false when the directory cannot be watched, or is watched already.
    bool watch(const fs::path& path, bool recursive = false);

    /// @return false when `path` was not being watched.
    bool unwatch(const fs::path& path);

    bool isWatching(const fs::path& path) const;

public:
    /// Emitted once per change, on the owning thread.
    signal<change> changed;

private:
    bool canMove() const override { return m_entries.empty(); }
    struct entry;

    bool arm(entry& e);
    void ready(entry& e);
    void closeEntry(entry& e);

    std::map<fs::path, std::unique_ptr<entry>> m_entries;

};

} // namespace scl2::event

#endif   // SCL2_DIRECTORY_WATCHER_SUPPORTED
