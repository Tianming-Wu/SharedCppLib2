#include "directory_watcher.hpp"

#if SCL2_DIRECTORY_WATCHER_SUPPORTED

#include "app.hpp"

#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <windows.h>

#include <cstring>
#include <utility>
#include <vector>

namespace scl2::event {

namespace {
    // Enough for a busy directory; Windows drops a batch that does not fit.
    constexpr size_t kBufferSize = 64 * 1024;

    constexpr DWORD kFilter = FILE_NOTIFY_CHANGE_FILE_NAME
                            | FILE_NOTIFY_CHANGE_DIR_NAME
                            | FILE_NOTIFY_CHANGE_LAST_WRITE
                            | FILE_NOTIFY_CHANGE_SIZE
                            | FILE_NOTIFY_CHANGE_CREATION;

    // A path as the user would name it, for keying the watches.
    fs::path normalize(const fs::path& path)
    {
        std::error_code ec;
        fs::path full = fs::weakly_canonical(path, ec);
        return ec ? fs::absolute(path, ec) : full;
    }
}

struct directory_watcher::entry {
    fs::path path;
    bool recursive = false;
    HANDLE directory = nullptr;
    HANDLE event = nullptr;
    std::vector<std::byte> buffer;
    OVERLAPPED overlapped{};

    // Released before the entry goes away, so a report that is already queued
    // finds its guard expired and does nothing.
    std::shared_ptr<void> alive;
    std::shared_ptr<void> registration;
};

directory_watcher::directory_watcher(object *parent)
    : object(parent)
{
}

directory_watcher::~directory_watcher()
{
    for (auto& pair : m_entries) closeEntry(*pair.second);
    m_entries.clear();
}

bool directory_watcher::watch(const fs::path &path, bool recursive)
{
    requireOwner();
    const fs::path full = normalize(path);
    if (full.empty() || m_entries.contains(full)) return false;

    HANDLE directory = CreateFileW(full.c_str(), FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (directory == INVALID_HANDLE_VALUE) return false;

    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!event) {
        CloseHandle(directory);
        return false;
    }

    auto e = std::make_unique<entry>();
    e->path = full;
    e->recursive = recursive;
    e->directory = directory;
    e->event = event;
    e->buffer.resize(kBufferSize);
    e->alive = std::make_shared<char>();

    auto* raw = e.get();
    std::weak_ptr<void> guard = e->alive;
    e->registration = event_loop::current()->watch(event, [this, raw, guard] {
        if (guard.expired()) return;   // the watch ended after this report was queued
        ready(*raw);
    });

    if (!e->registration || !arm(*e)) {
        closeEntry(*e);
        return false;
    }

    m_entries.emplace(full, std::move(e));
    return true;
}

bool directory_watcher::unwatch(const fs::path &path)
{
    requireOwner();
    auto it = m_entries.find(normalize(path));
    if (it == m_entries.end()) return false;

    closeEntry(*it->second);
    m_entries.erase(it);
    return true;
}

bool directory_watcher::isWatching(const fs::path &path) const
{
    return m_entries.contains(normalize(path));
}

bool directory_watcher::arm(entry &e)
{
    ::ResetEvent(e.event);
    std::memset(&e.overlapped, 0, sizeof e.overlapped);
    e.overlapped.hEvent = e.event;

    return ::ReadDirectoryChangesW(e.directory, e.buffer.data(),
        static_cast<DWORD>(e.buffer.size()), e.recursive ? TRUE : FALSE,
        kFilter, nullptr, &e.overlapped, nullptr) != FALSE;
}

void directory_watcher::ready(entry &e)
{
    DWORD bytes = 0;
    if (!::GetOverlappedResult(e.directory, &e.overlapped, &bytes, FALSE)) {
        // The read failed, the directory being gone for instance. Arming again is
        // either going to fail too, which stops nothing but wastes nothing, or it
        // succeeds and the watch carries on.
        arm(e);
        return;
    }

    // Windows reports zero bytes when the changes did not fit in the buffer.
    std::vector<change> found;
    fs::path renamedFrom;

    if (bytes > 0) {
        auto* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(e.buffer.data());

        for (;;) {
            const fs::path file =
                e.path / fs::path(std::wstring(info->FileName, info->FileNameLength / sizeof(WCHAR)));

            switch (info->Action) {
            case FILE_ACTION_ADDED:
                found.push_back({ file, change_action::added, {} });
                break;
            case FILE_ACTION_REMOVED:
                found.push_back({ file, change_action::removed, {} });
                break;
            case FILE_ACTION_MODIFIED:
                found.push_back({ file, change_action::modified, {} });
                break;
            case FILE_ACTION_RENAMED_OLD_NAME:
                renamedFrom = file;
                break;
            case FILE_ACTION_RENAMED_NEW_NAME:
                found.push_back({ file, change_action::renamed, renamedFrom });
                renamedFrom.clear();
                break;
            default:
                break;
            }

            if (!info->NextEntryOffset) break;
            info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(
                reinterpret_cast<const std::byte*>(info) + info->NextEntryOffset);
        }
    }

    // Arm again first: the slots that report run in a later tick, but keeping the
    // read pending here means no change is missed in between.
    arm(e);

    for (const change& c : found) changed.emit(c);
}

void directory_watcher::closeEntry(entry &e)
{
    e.alive.reset();
    e.registration.reset();

    if (e.directory) {
        // The kernel is still reading into the buffer: cancel, and wait until it
        // has let go, before the buffer and the handle go away.
        ::CancelIoEx(e.directory, &e.overlapped);
        DWORD ignored = 0;
        ::GetOverlappedResult(e.directory, &e.overlapped, &ignored, TRUE);

        ::CloseHandle(e.directory);
        e.directory = nullptr;
    }

    if (e.event) {
        ::CloseHandle(e.event);
        e.event = nullptr;
    }
}

} // namespace scl2::event

#endif   // SCL2_DIRECTORY_WATCHER_SUPPORTED
