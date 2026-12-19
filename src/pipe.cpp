#include "pipe.hpp"

// The other half of the variant guard in scl2mode.hpp.
SCL2_MODE_DEFINE

#if SCL2_PIPE_SUPPORTED

#include "platform.hpp"

#include <accctrl.h>
#include <aclapi.h>
#include <sddl.h>

#include <thread>
#include <chrono>
#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace scl2::pipe {

namespace {

// The class members hold winhandle_t, an scl2 type the header can name without pulling in a
// Windows header. Win32 wants HANDLE, so both conversions live here.
inline HANDLE H(winhandle_t h) noexcept { return scl2::to_handle<HANDLE>(h); }
inline winhandle_t as_winhandle(HANDLE h) noexcept { return scl2::from_handle(h); }

// Whether a handle is set, and is not INVALID_HANDLE_VALUE.
inline bool is_open(winhandle_t h) noexcept { return h != nullptr && H(h) != INVALID_HANDLE_VALUE; }

// m_overlapped_connect is a void* in the header, for the same reason.
inline OVERLAPPED* ov(void* p) noexcept { return static_cast<OVERLAPPED*>(p); }

// A connection can be asked to stop waiting in two ways: by itself (cancel()) and by its server
// (stop() signals the event every connection it handed out holds a copy of). Both are just
// events, so one wait can cover the I/O and both of them at once.
//
// The waits in this file are at most three objects long, and callers pass an array of three.
DWORD append_cancel_events(winhandle_t own, winhandle_t shared, HANDLE* waits, DWORD count) noexcept
{
    if (is_open(own)) {
        waits[count++] = H(own);
    }
    if (is_open(shared)) {
        waits[count++] = H(shared);
    }
    return count;
}

// Whether either cancel event is signalled. For the paths that poll instead of waiting.
bool cancel_signalled(winhandle_t own, winhandle_t shared) noexcept
{
    return (is_open(own) && WaitForSingleObject(H(own), 0) == WAIT_OBJECT_0)
        || (is_open(shared) && WaitForSingleObject(H(shared), 0) == WAIT_OBJECT_0);
}

// FlushFileBuffers does not return until the other end of the pipe has read everything this
// end has written, and it takes no timeout and cannot be cancelled. A timeout therefore needs
// a helper thread: the handle is duplicated first, so that the worker still holds a valid
// handle when the caller gives up, and so that the connection going away is what releases it.
struct flush_job {
    HANDLE pipe = INVALID_HANDLE_VALUE;
    HANDLE finished = nullptr;
    BOOL ok = FALSE;
    DWORD error = 0;

    ~flush_job() { if (finished) CloseHandle(finished); }
};

// True when the peer has read everything written so far. A negative timeout waits it out on
// this thread instead, which needs no helper and - a blocking call being uncancellable - cannot
// be stopped by a cancel either. `error` is filled in only when the flush actually ran and
// failed; a timeout or a cancel leaves it at 0.
bool flush_pipe(winhandle_t pipe, std::chrono::milliseconds timeout,
                winhandle_t cancel_event, winhandle_t shared_cancel_event, DWORD* error)
{
    if (timeout.count() < 0) {
        const BOOL ok = FlushFileBuffers(H(pipe));
        if (!ok && error) {
            *error = GetLastError();
        }
        return ok != 0;
    }

    HANDLE duplicate = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), H(pipe), GetCurrentProcess(), &duplicate,
                         0, FALSE, DUPLICATE_SAME_ACCESS)) {
        if (error) {
            *error = GetLastError();
        }
        return false;
    }

    auto job = std::make_shared<flush_job>();
    job->pipe = duplicate;
    job->finished = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!job->finished) {
        CloseHandle(duplicate);
        return false;
    }

    // The worker keeps a reference to the job, so the job outlives this call when the flush
    // is left waiting: an unanswered one ends when the peer reads, or when the pipe is gone.
    std::thread([job] {
        job->ok = FlushFileBuffers(job->pipe);
        if (!job->ok) {
            job->error = GetLastError();
        }
        CloseHandle(job->pipe);
        job->pipe = INVALID_HANDLE_VALUE;
        SetEvent(job->finished);
    }).detach();

    // Giving up here does not stop that work: the flush itself has no way to be cancelled, so
    // the helper thread keeps waiting and ends when the peer reads or the connection closes.
    HANDLE waits[3] = { job->finished, nullptr, nullptr };
    const DWORD wait_count = append_cancel_events(cancel_event, shared_cancel_event, waits, 1);

    const DWORD waited = WaitForMultipleObjects(wait_count, waits, FALSE,
                                               static_cast<DWORD>(timeout.count()));
    if (waited != WAIT_OBJECT_0) {
        return false;
    }

    if (!job->ok && error) {
        *error = job->error;
    }
    return job->ok != 0;
}

// The exception message: what went wrong, in the system's own words. platform already owns the
// FormatMessage plumbing, so this is only the pipe-specific framing around it.
std::string errorText(DWORD error)
{
    if (!error) {
        return "pipe connection broken";
    }

    std::string text = "pipe connection broken (error " + std::to_string(error) + ")";
    const std::string message = platform::windows::TranslateError(error);
    if (!message.empty()) {
        text += ": ";
        text += message;
    }
    return text;
}

// Records that the connection is gone. Throwing is opt-in, and this is the only place that
// decides it, so both classes behave the same way.
void mark_broken(bool& broken, bool throw_on_broken, DWORD error)
{
    broken = true;
    if (throw_on_broken) {
        throw connection_broken(errorText(error));
    }
}

// How much a read that ended in ERROR_MORE_DATA did transfer: the count belongs to the
// operation, not to the call.
DWORD transferred_so_far(HANDLE pipe, OVERLAPPED& ov)
{
    DWORD count = 0;
    if (!GetOverlappedResult(pipe, &ov, &count, FALSE)) count = static_cast<DWORD>(ov.InternalHigh);
    return count;
}

// One read or write on a handle that was opened with FILE_FLAG_OVERLAPPED, done the way the API
// asks for.
//
// The overlapped flag belongs to the handle, not to the call: every operation needs an OVERLAPPED
// of its own. Passing nullptr instead is documented to be able to report an operation as complete
// while it is not, and the byte count that comes back with it can be the wrong one.
//
// That OVERLAPPED, its event and the caller's buffer all have to stay valid until the kernel is
// finished with them, so the pair is a local here and the operation is waited out before this
// returns. Nothing is left pending when it does.
//
// @param writing      true for WriteFile, false for ReadFile
// @param transferred  how much the operation really moved
// @param error        0, or the error it ended with
// @return true when the operation completed
bool overlapped_transfer(bool writing, HANDLE pipe, const void* buffer, DWORD bytes,
                         DWORD& transferred, DWORD& error)
{
    OVERLAPPED ov = {};
    HANDLE event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!event) {
        transferred = 0;
        error = GetLastError();
        return false;
    }
    ov.hEvent = event;

    transferred = 0;
    error = 0;
    bool completed = false;

    // ReadFile wants a mutable pointer; it only ever writes into the buffer.
    void* destination = const_cast<void*>(buffer);

    const BOOL started = writing
        ? WriteFile(pipe, buffer, bytes, &transferred, &ov)
        : ReadFile(pipe, destination, bytes, &transferred, &ov);

    if (started) {
        // An overlapped call can report success with a byte count that is not the final one, so
        // ask the operation itself.
        if (GetOverlappedResult(pipe, &ov, &transferred, FALSE)) {
            completed = true;
        } else {
            error = GetLastError();
            if (error == ERROR_MORE_DATA) transferred = transferred_so_far(pipe, ov);
        }
    } else {
        error = GetLastError();
        if (error == ERROR_IO_PENDING) {
            // The reason for all of this: do not return while the kernel still owns the buffer
            // and the OVERLAPPED.
            if (GetOverlappedResult(pipe, &ov, &transferred, TRUE)) {
                completed = true;
                error = 0;
            } else {
                error = GetLastError();
                if (error == ERROR_MORE_DATA) transferred = transferred_so_far(pipe, ov);
            }
        } else if (error == ERROR_MORE_DATA) {
            // A message longer than the buffer: the read did not complete, but data did arrive.
            transferred = transferred_so_far(pipe, ov);
        }
    }

    CloseHandle(event);
    return completed;
}

// Owns the block permissions::getSecurityDescriptor() hands out. A descriptor only has to
// outlive the CreateNamedPipe call that uses it, so the block goes away with the scope that
// asked for it.
struct local_sd {
    PSECURITY_DESCRIPTOR sd = nullptr;

    explicit local_sd(PSECURITY_DESCRIPTOR descriptor) : sd(descriptor) {}
    local_sd(const local_sd&) = delete;
    local_sd& operator=(const local_sd&) = delete;
    ~local_sd() { if (sd != nullptr) LocalFree(sd); }
};

// What went wrong while building a descriptor or creating a pipe: the step, the code, and the
// system's own text. A code of 0 means the step did not set one.
std::string withSystemError(const char* step, DWORD code)
{
    std::string text = step;
    if (code != 0) {
        text += " (error " + std::to_string(code) + ")";
        const std::string message = platform::windows::TranslateError(code);
        if (!message.empty()) {
            text += ": ";
            text += message;
        }
    }
    return text;
}

// A descriptor whose DACL is one explicit ACE list. The ACL is copied into the same block as
// the descriptor, right after it (SECURITY_DESCRIPTOR_MIN_LENGTH bytes, still DWORD aligned):
// a descriptor only points at its DACL, so freeing it alone would leave the ACL behind.
PSECURITY_DESCRIPTOR descriptorWithEntries(EXPLICIT_ACCESS& entry, std::string* error,
                                           const char* step)
{
    PACL acl = nullptr;
    DWORD code = SetEntriesInAcl(1, &entry, nullptr, &acl);
    if (code != ERROR_SUCCESS) {
        if (error) *error = withSystemError(step, code);
        return nullptr;
    }

    PSECURITY_DESCRIPTOR sd =
        (PSECURITY_DESCRIPTOR)LocalAlloc(LPTR, SECURITY_DESCRIPTOR_MIN_LENGTH + acl->AclSize);
    if (sd == nullptr) {
        code = GetLastError();
        LocalFree(acl);
        if (error) *error = withSystemError("LocalAlloc(security descriptor) failed", code);
        return nullptr;
    }

    PACL embedded = (PACL)((BYTE*)sd + SECURITY_DESCRIPTOR_MIN_LENGTH);
    memcpy(embedded, acl, acl->AclSize);
    LocalFree(acl);

    if (!InitializeSecurityDescriptor(sd, SECURITY_DESCRIPTOR_REVISION)) {
        code = GetLastError();
        LocalFree(sd);
        if (error) *error = withSystemError("InitializeSecurityDescriptor failed", code);
        return nullptr;
    }
    if (!SetSecurityDescriptorDacl(sd, TRUE, embedded, FALSE)) {
        code = GetLastError();
        LocalFree(sd);
        if (error) *error = withSystemError("SetSecurityDescriptorDacl failed", code);
        return nullptr;
    }
    return sd;
}

} // namespace

static inline bool isBrokenError(DWORD err)
{
    return err == ERROR_BROKEN_PIPE || err == ERROR_NO_DATA || err == ERROR_PIPE_NOT_CONNECTED;
}

// Returns the PIPE_TYPE_* | PIPE_READMODE_* flags for a given mode.
static inline DWORD pipeModeFlags(mode pipe_mode)
{
    switch (pipe_mode) {
    case mode::Message:
    case mode::MessageChunk:
        return PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT;
    case mode::Byte:
    default:
        return PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT;
    }
}

// For client handles, the read mode may need to be set explicitly after CreateFile.
static inline DWORD pipeReadModeFlag(mode pipe_mode)
{
    return (pipe_mode == mode::Byte) ? PIPE_READMODE_BYTE : PIPE_READMODE_MESSAGE;
}

static inline bool applyPipeReadMode(winhandle_t hpipe, mode pipe_mode)
{
    DWORD readMode = pipeReadModeFlag(pipe_mode);
    return SetNamedPipeHandleState(H(hpipe), &readMode, nullptr, nullptr) != 0;
}

server_client::server_client(winhandle_t hpipe, size_t buffer_size, mode pipe_mode,
                             winhandle_t cancel_event)
    : m_pipe(hpipe),
      m_cancel_event(as_winhandle(CreateEventA(nullptr, TRUE, FALSE, nullptr))),
      m_shared_cancel_event(cancel_event),
      m_mode(pipe_mode),
      m_buffer_size(buffer_size)
{
}

server_client::~server_client()
{
    reset();
}

server_client::server_client(server_client&& another)
    : m_pipe(another.m_pipe),
      m_cancel_event(another.m_cancel_event),
      m_shared_cancel_event(another.m_shared_cancel_event),
      m_read_buffer(std::move(another.m_read_buffer)),
      m_broken(another.m_broken),
      m_throw_on_broken(another.m_throw_on_broken),
      m_message_incomplete(another.m_message_incomplete),
      m_mode(another.m_mode),
      m_buffer_size(another.m_buffer_size)
{
    another.m_pipe = nullptr;
    another.m_cancel_event = nullptr;
    another.m_shared_cancel_event = nullptr;
}

server_client& server_client::operator=(server_client&& another)
{
    if (this != &another) {
        reset();
        m_pipe = another.m_pipe;
        m_cancel_event = another.m_cancel_event;
        m_shared_cancel_event = another.m_shared_cancel_event;
        m_read_buffer = std::move(another.m_read_buffer);
        m_broken = another.m_broken;
        m_throw_on_broken = another.m_throw_on_broken;
        m_message_incomplete = another.m_message_incomplete;
        m_mode = another.m_mode;
        m_buffer_size = another.m_buffer_size;
        another.m_pipe = nullptr;
        another.m_cancel_event = nullptr;
        another.m_shared_cancel_event = nullptr;
    }
    return *this;
}

permissions::permissions()
    : m_preset(permission_preset::Default)
{
}

permissions::permissions(permission_preset preset)
    : m_preset(preset)
{
}

void *permissions::getSecurityDescriptor(std::string* error) const
{
    if(m_preset == permission_preset::None) {
        return nullptr;
    }

    switch(m_preset) {
    case permission_preset::Default:
        return nullptr; // 使用默认安全描述符
    case permission_preset::Everyone: {
        // Use the well-known SID for "Everyone" (S-1-1-0) instead of a locale-dependent
        // name like L"Everyone". On non-English Windows the name lookup in
        // SetEntriesInAcl fails silently, causing getSecurityDescriptor() to return
        // nullptr, which makes CreateNamedPipeA fall back to the process default SD
        // (typically Administrator-only for privileged services).
        PSID pEveryoneSid = nullptr;
        SID_IDENTIFIER_AUTHORITY worldAuth = SECURITY_WORLD_SID_AUTHORITY;
        if (!AllocateAndInitializeSid(&worldAuth, 1, SECURITY_WORLD_RID,
                                      0, 0, 0, 0, 0, 0, 0, &pEveryoneSid)) {
            return nullptr;
        }

        EXPLICIT_ACCESS ea = {};
        ea.grfAccessPermissions = GENERIC_READ | GENERIC_WRITE;
        ea.grfAccessMode        = SET_ACCESS;
        ea.grfInheritance       = NO_INHERITANCE;
        ea.Trustee.TrusteeForm  = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType  = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea.Trustee.ptstrName    = (LPTSTR)pEveryoneSid;

        PACL acl = nullptr;
        PSECURITY_DESCRIPTOR sd = nullptr;

        if (SetEntriesInAcl(1, &ea, nullptr, &acl) == ERROR_SUCCESS) {
            // The DACL goes into the same block as the descriptor, right after it (20 bytes,
            // still DWORD aligned), so that the caller only has to free what it is given.
            // SetEntriesInAcl allocates the ACL separately, and a descriptor only points at
            // its DACL - freeing the descriptor alone would leave that block behind.
            const DWORD aclSize = acl->AclSize;
            sd = (PSECURITY_DESCRIPTOR)LocalAlloc(LPTR, SECURITY_DESCRIPTOR_MIN_LENGTH + aclSize);
            if (sd) {
                PACL embedded = (PACL)((BYTE*)sd + SECURITY_DESCRIPTOR_MIN_LENGTH);
                memcpy(embedded, acl, aclSize);
                if (InitializeSecurityDescriptor(sd, SECURITY_DESCRIPTOR_REVISION) &&
                    SetSecurityDescriptorDacl(sd, TRUE, embedded, FALSE)) {
                    FreeSid(pEveryoneSid);
                    LocalFree(acl);
                    return sd;
                }
                LocalFree(sd);
            }
            LocalFree(acl);
        }
        FreeSid(pEveryoneSid);
        return nullptr;
    }
    case permission_preset::SameSID: {
        // The current user, named by the SID in the process token rather than by a
        // locale-dependent account name: the token is where Windows itself keeps it.
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
            if (error) *error = withSystemError("OpenProcessToken failed", GetLastError());
            return nullptr;
        }

        DWORD needed = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
        DWORD code = GetLastError();
        if (needed == 0 || (code != ERROR_INSUFFICIENT_BUFFER && code != ERROR_SUCCESS)) {
            CloseHandle(token);
            if (error) *error = withSystemError("GetTokenInformation(TokenUser, size) failed", code);
            return nullptr;
        }

        std::vector<BYTE> user = std::vector<BYTE>(needed);
        if (!GetTokenInformation(token, TokenUser, user.data(), needed, &needed)) {
            code = GetLastError();
            CloseHandle(token);
            if (error) *error = withSystemError("GetTokenInformation(TokenUser) failed", code);
            return nullptr;
        }
        CloseHandle(token);

        EXPLICIT_ACCESS ea = {};
        ea.grfAccessPermissions = GENERIC_READ | GENERIC_WRITE;
        ea.grfAccessMode        = SET_ACCESS;
        ea.grfInheritance       = NO_INHERITANCE;
        ea.Trustee.TrusteeForm  = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType  = TRUSTEE_IS_USER;
        ea.Trustee.ptstrName    = (LPTSTR)((TOKEN_USER*)user.data())->User.Sid;

        return descriptorWithEntries(ea, error, "SetEntriesInAcl(SameSID) failed");
    }
    case permission_preset::Administrators: {
        // D:(A;;GA;;;BA)(A;;GA;;;SY) - Administrators and LocalSystem, and nobody else.
        //
        // The SDDL is converted once and kept as a prototype, but what the caller gets is a
        // copy: the caller owns what it is given and frees it with LocalFree (both call sites
        // do), and a descriptor a pipe was created from has to stay alive for as long as that
        // pipe does. Handing out the prototype itself meant the first free left a dangling
        // pointer behind and the next one freed the same block twice - which is what took the
        // service down on its first control-channel connection, in release builds only,
        // because that is the only configuration where this preset is used.
        static PSECURITY_DESCRIPTOR prototype = []() -> PSECURITY_DESCRIPTOR {
            PSECURITY_DESCRIPTOR descriptor = nullptr;
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorA(
                    "D:(A;;GA;;;BA)(A;;GA;;;SY)", SDDL_REVISION_1, &descriptor, nullptr)) {
                return nullptr;
            }
            return descriptor;
        }();

        if (prototype == nullptr) {
            return nullptr;
        }

        // A self-relative descriptor, so its length covers the ACL it carries as well.
        const DWORD size = GetSecurityDescriptorLength(prototype);
        void* copy = LocalAlloc(LPTR, size);
        if (copy == nullptr) {
            return nullptr;
        }

        memcpy(copy, prototype, size);
        return copy;
    }
    case permission_preset::None:
    default:
        return nullptr;
    }
}

bool permissions::requiresSecurityDescriptor() const
{
    switch (m_preset) {
    case permission_preset::Everyone:
    case permission_preset::SameSID:
    case permission_preset::Administrators:
        return true;
    case permission_preset::None:
    case permission_preset::Default:
    default:
        return false;
    }
}

bool server_client::valid()
{
    return (is_open(m_pipe) && !m_broken);
}

bool server_client::broken() const
{
    return m_broken;
}

void server_client::setThrowOnBroken(bool enabled)
{
    m_throw_on_broken = enabled;
}

bool server_client::throwOnBroken() const
{
    return m_throw_on_broken;
}

void server_client::cancel()
{
    if (is_open(m_cancel_event)) {
        SetEvent(H(m_cancel_event));
    }
}

bool server_client::cancelled() const
{
    return cancel_signalled(m_cancel_event, m_shared_cancel_event);
}

size_t server_client::appendCancelEvents(void** waits, size_t count) const
{
    // The server's stop event is a second way to be cancelled: server::stop() signals the one
    // copy every connection it handed out holds.
    return append_cancel_events(m_cancel_event, m_shared_cancel_event, waits, static_cast<DWORD>(count));
}

size_t server_client::available()
{
    // Return buffered data + pipe data
    DWORD bytesAvailable = 0;
    if (PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
        return m_read_buffer.size() + bytesAvailable;
    }

    // The only reason this can fail is that the connection is gone, so even a plain look
    // records it.
    const DWORD error = GetLastError();
    if (isBrokenError(error)) {
        mark_broken(m_broken, m_throw_on_broken, error);
    }
    return m_read_buffer.size();
}

scl2::bytearray server_client::read(size_t bytes)
{
    // In Message mode, read() is intentionally disabled:
    // a partial read would silently discard the rest of the message.
    // Call readAll() to consume a complete message.
    if (m_mode == mode::Message) {
        return scl2::bytearray();
    }

    scl2::bytearray result;
    
    // First, read from internal buffer
    if (!m_read_buffer.empty()) {
        size_t fromBuffer = (std::min)(bytes, m_read_buffer.size());
        result.append(m_read_buffer.data(), fromBuffer);
        
        // Remove consumed bytes from buffer
        if (fromBuffer < m_read_buffer.size()) {
            scl2::bytearray remaining(m_read_buffer.data() + fromBuffer, m_read_buffer.size() - fromBuffer);
            m_read_buffer = remaining;
        } else {
            m_read_buffer.clear();
        }
        
        bytes -= fromBuffer;
        
        if (bytes == 0) {
            return result;
        }
    }
    
    // Then read from pipe
    DWORD bytesRead = 0;
    DWORD ioError = 0;
    scl2::bytearray buffer;
    buffer.resize(bytes);

    if (!overlapped_transfer(false, H(m_pipe), buffer.data(), static_cast<DWORD>(bytes), bytesRead, ioError)) {
        if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
        return result;
    }
    
    if (bytesRead > 0) {
        buffer.resize(bytesRead);
        result.append(buffer.data(), bytesRead);
    }
    
    return result;
}

scl2::bytearray server_client::readAll()
{
    scl2::bytearray result;
    
    // First, get buffered data (applies to all modes)
    if (!m_read_buffer.empty()) {
        result = m_read_buffer;
        m_read_buffer.clear();
    }

    if (m_mode == mode::Message || m_mode == mode::MessageChunk) {
        // A wait may have pulled a whole message in already, and then there is nothing left to
        // read - reading on would block until the next message arrives.
        if (!result.empty() && !m_message_incomplete) {
            return result;
        }

        // In message mode, ReadFile returns ERROR_MORE_DATA when the buffer is smaller
        // than the message. Loop until one complete message is read (ReadFile returns TRUE)
        // or a real error occurs. Do NOT use PeekNamedPipe here; its bytesAvailable only
        // reflects the first chunk and would cause us to loop endlessly on large messages.
        while (true) {
            scl2::bytearray chunk;
            chunk.resize(m_buffer_size);
            DWORD bytesRead = 0;
            DWORD ioError = 0;
            const bool ok = overlapped_transfer(false, H(m_pipe), chunk.data(),
                                                static_cast<DWORD>(m_buffer_size), bytesRead, ioError);
            if (bytesRead > 0) {
                chunk.resize(bytesRead);
                result.append(chunk.data(), bytesRead);
            }
            if (ok) {
                m_message_incomplete = false;
                break; // complete message consumed
            }
            if (ioError == ERROR_MORE_DATA) {
                m_message_incomplete = true;
                continue; // more chunks of this message remain
            }
            if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
            break;
        }
        return result;
    }

    // Byte mode: drain all currently available data
    DWORD bytesAvailable = 0;
    if (!PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
        if (isBrokenError(GetLastError())) mark_broken(m_broken, m_throw_on_broken, GetLastError());
        return result;
    }

    while (bytesAvailable > 0) {
        DWORD toRead = static_cast<DWORD>((bytesAvailable > m_buffer_size) ? m_buffer_size : bytesAvailable);
        scl2::bytearray buffer;
        buffer.resize(toRead);
        DWORD bytesRead = 0;
        
        DWORD ioError = 0;
        if (!overlapped_transfer(false, H(m_pipe), buffer.data(), toRead, bytesRead, ioError)) {
            if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
            break;
        }

        if (bytesRead == 0) {
            // A blocking read that answers with nothing means the other end closed.
            mark_broken(m_broken, m_throw_on_broken, ERROR_BROKEN_PIPE);
            break;
        }

        buffer.resize(bytesRead);
        result.append(buffer.data(), bytesRead);

        if (!PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
            if (isBrokenError(GetLastError())) mark_broken(m_broken, m_throw_on_broken, GetLastError());
            break;
        }
    }

    return result;
}

bool server_client::readable()
{
    return available() > 0;
}

bool server_client::waitForReadyRead(std::chrono::milliseconds timeout)
{
    if (!is_open(m_pipe)) {
        return false;
    }

    // Being asked to stop wins over data that is already waiting: a cancelled connection is on
    // its way out, and the caller is not going to handle what is left.
    if (cancelled()) {
        return false;
    }

    // Quick check: if buffer already has data, return immediately
    if (!m_read_buffer.empty()) {
        return true;
    }

    // Quick check: if pipe has data available, return immediately
    DWORD bytesAvailable = 0;
    if (PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
        if (bytesAvailable > 0) {
            return true;
        }
    } else if (isBrokenError(GetLastError())) {
        mark_broken(m_broken, m_throw_on_broken, GetLastError());
        return false;
    }

    // One path for both modes: an overlapped read brings the data into the buffer, and the wait
    // covers the timeout and both cancel events. Message mode used to poll every 5 ms instead so
    // that it never touched the pipe - readAll() reassembles from the buffer, so it may.

    // Create an event for overlapped read
    HANDLE hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!hEvent || hEvent == INVALID_HANDLE_VALUE) {
        return false;
    }

    OVERLAPPED overlapped = {};
    ZeroMemory(&overlapped, sizeof(OVERLAPPED));
    overlapped.hEvent = hEvent;

    // Prepare buffer for reading
    scl2::bytearray tempBuffer;
    tempBuffer.resize(m_buffer_size);
    DWORD bytesRead = 0;

    // Initiate overlapped read
    BOOL readResult = ReadFile(H(m_pipe), tempBuffer.data(), static_cast<DWORD>(m_buffer_size), &bytesRead, &overlapped);
    
    // Wait for the read to complete, or for this connection to be cancelled. A cancel and a
    // timeout land in the same place below: the operation is dropped and false is answered.
    HANDLE waits[3] = { hEvent, nullptr, nullptr };
    const DWORD wait_count = static_cast<DWORD>(appendCancelEvents(waits, 1));

    DWORD dwTimeout = (timeout.count() < 0) ? INFINITE : static_cast<DWORD>(timeout.count());
    
    if (!readResult) {
        DWORD dwError = GetLastError();
        if (dwError == ERROR_IO_PENDING) {
            // Operation is pending, wait for it
            DWORD dwWaitResult = WaitForMultipleObjects(wait_count, waits, FALSE, dwTimeout);
            
            if (dwWaitResult == WAIT_OBJECT_0) {
                // Get the result
                DWORD gorErr = 0;
                if (GetOverlappedResult(H(m_pipe), &overlapped, &bytesRead, FALSE)) {
                    gorErr = 0; // complete
                } else {
                    gorErr = GetLastError();
                }
                // ERROR_MORE_DATA means the buffer was too small for the message -
                // data WAS written; treat as success (readAll will reassemble the rest).
                if (bytesRead > 0 && (gorErr == 0 || gorErr == ERROR_MORE_DATA)) {
                    tempBuffer.resize(bytesRead);
                    m_read_buffer.append(tempBuffer.data(), bytesRead);
                    m_message_incomplete = (gorErr == ERROR_MORE_DATA);
                    CloseHandle(hEvent);
                    return true;
                }
                if (gorErr != 0 && gorErr != ERROR_MORE_DATA) {
                    if (isBrokenError(gorErr)) mark_broken(m_broken, m_throw_on_broken, gorErr);
                }
            }
            
            // Giving up does not throw away what arrived: the read may have completed just
            // before, and those bytes are already out of the pipe.
            DWORD arrived = 0;
            DWORD arrivalError = 0;
            if (!GetOverlappedResult(H(m_pipe), &overlapped, &arrived, FALSE)) {
                arrivalError = GetLastError();
            }
            if (arrived > 0 && (arrivalError == 0 || arrivalError == ERROR_MORE_DATA)) {
                tempBuffer.resize(arrived);
                m_read_buffer.append(tempBuffer.data(), arrived);
                m_message_incomplete = (arrivalError == ERROR_MORE_DATA);
            }

            // Timeout, cancel or error - the read is dropped either way.
            CancelIoEx(H(m_pipe), &overlapped);

            // CancelIoEx only marks the operation, it does not wait for it. The kernel keeps
            // writing into the OVERLAPPED, the event and the buffer until it is done, so wait
            // here, before all three go away with this stack frame.
            DWORD dropped = 0;
            GetOverlappedResult(H(m_pipe), &overlapped, &dropped, TRUE);

            CloseHandle(hEvent);
            return false;
        } else if (dwError == ERROR_MORE_DATA) {
            // **A message longer than the buffer is not an error, it is data.** In message mode an
            // overlapped ReadFile whose message does not fit answers *immediately* with
            // ERROR_MORE_DATA: the first m_buffer_size bytes have been taken out of the pipe and the
            // rest is still there. Returning false here threw those bytes away and told the caller
            // there was nothing -- and because it only happens when the peer answered fast enough for
            // the read to complete at once, it was a race: a 5472-byte reply against a 4 KiB buffer
            // failed about one time in eight, which reads like a flaky connection rather than a
            // dropped message.
            //
            // The pending path above has always handled this case; this is the same case arriving
            // synchronously, so it is handled the same way.
            DWORD got = bytesRead;
            if (!GetOverlappedResult(H(m_pipe), &overlapped, &got, FALSE) &&
                GetLastError() != ERROR_MORE_DATA) {
                CloseHandle(hEvent);
                return false;
            }
            if (got > 0) {
                tempBuffer.resize(got);
                m_read_buffer.append(tempBuffer.data(), got);
                m_message_incomplete = true;
                CloseHandle(hEvent);
                return true;
            }
            CloseHandle(hEvent);
            return false;
        } else {
            // Immediate error
            if (isBrokenError(dwError)) mark_broken(m_broken, m_throw_on_broken, dwError);
            CloseHandle(hEvent);
            return false;
        }
    }

    // ReadFile succeeded immediately
    // Even for immediate success in overlapped mode, use GetOverlappedResult for accurate bytesRead
    {
        DWORD gorErr = 0;
        if (!GetOverlappedResult(H(m_pipe), &overlapped, &bytesRead, FALSE)) {
            gorErr = GetLastError();
        }
        if (bytesRead > 0 && (gorErr == 0 || gorErr == ERROR_MORE_DATA)) {
            tempBuffer.resize(bytesRead);
            m_read_buffer.append(tempBuffer.data(), bytesRead);
            m_message_incomplete = (gorErr == ERROR_MORE_DATA);
            CloseHandle(hEvent);
            return true;
        }
        if (gorErr != 0 && gorErr != ERROR_MORE_DATA) {
            if (isBrokenError(gorErr)) mark_broken(m_broken, m_throw_on_broken, gorErr);
        }
    }
    
    CloseHandle(hEvent);
    return false;
}

size_t server_client::write(const scl2::bytearray &data)
{
    DWORD bytesWritten = 0;
    DWORD ioError = 0;
    if (!overlapped_transfer(true, H(m_pipe), data.data(), DWORD(data.size()), bytesWritten, ioError)) {
        if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
        return 0;
    }
    return bytesWritten;
}

bool server_client::waitForFinished(std::chrono::milliseconds timeout)
{
    if (!is_open(m_pipe)) {
        return false;
    }

    DWORD error = 0;
    const bool finished = flush_pipe(m_pipe, timeout, m_cancel_event, m_shared_cancel_event, &error);
    if (isBrokenError(error)) {
        mark_broken(m_broken, m_throw_on_broken, error);
    }
    return finished;
}

#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable: 4996)  // the acknowledge helpers are deprecated
#endif

bool server_client::acknowledge()
{
    scl2::bytearray ack;
    ack.append(acknowledge_token);
    return write(ack) == 1;
}

bool server_client::waitForAcknowledged(std::chrono::milliseconds timeout)
{
    if (!waitForReadyRead(timeout)) {
        return false;
    }

    scl2::bytearray data = readAll();
    return data.size() == 1 && data.data()[0] == acknowledge_token;
}

#if defined(_MSC_VER)
    #pragma warning(pop)
#endif

bool server_client::close()
{
    const bool was_open = is_open(m_pipe);
    reset();
    return was_open;
}

bool server_client::reset()
{
    if (!is_open(m_pipe)) {
        return true;    // already reset is not a failure
    }

    DisconnectNamedPipe(H(m_pipe));
    CloseHandle(H(m_pipe));
    m_pipe = nullptr;

    // The cancel events belong to this connection, and a released one is of no use to anyone.
    if (is_open(m_cancel_event)) {
        CloseHandle(H(m_cancel_event));
        m_cancel_event = nullptr;
    }
    if (is_open(m_shared_cancel_event)) {
        CloseHandle(H(m_shared_cancel_event));
        m_shared_cancel_event = nullptr;
    }

    m_message_incomplete = false;   // a released connection has no message in progress
    return true;
}

size_t server_client::bufferSize() const
{
    return m_buffer_size;
}

void *server_client::nativeHandle() const
{
    return H(m_pipe);
}

server::server(const std::string &name, const permissions &permissions)
    : m_name(name), m_permissions(permissions), m_pipe(nullptr),
      m_connect_event(nullptr), m_stop_event(nullptr), m_overlapped_connect(nullptr)
{
}

server::~server()
{
    stop();
    cleanup();
}

bool server::start()
{
    // Starting from any state replaces whatever was there: a second start() used to overwrite
    // the handles instead of closing them.
    cleanup();

    m_stopped = false; // We do allow restarting a stopped server, so reset the flag here.
    m_last_error.clear();

    // The descriptor is built before anything is created. A preset that cannot build one makes
    // start() fail here, with the reason kept in lastError(), rather than creating the pipe with
    // the process default - a different set of permissions than the caller asked for.
    std::string sd_error;
    local_sd sd{ m_permissions.getSecurityDescriptor(&sd_error) };
    if (sd.sd == nullptr && m_permissions.requiresSecurityDescriptor()) {
        m_last_error = "cannot build the security descriptor: " + sd_error;
        return false;
    }

    // Create stop event for clean shutdown
    m_stop_event = as_winhandle(CreateEventA(nullptr, TRUE, FALSE, nullptr));
    if (!is_open(m_stop_event)) {
        m_last_error = withSystemError("CreateEventA(stop) failed", GetLastError());
        return false;
    }

    // Create event for connect notification
    m_connect_event = as_winhandle(CreateEventA(nullptr, TRUE, FALSE, nullptr));
    if (!is_open(m_connect_event)) {
        m_last_error = withSystemError("CreateEventA(connect) failed", GetLastError());
        CloseHandle(H(m_stop_event));
        m_stop_event = nullptr;
        return false;
    }

    // Allocate OVERLAPPED structure for async connect
    m_overlapped_connect = new OVERLAPPED();
    if (!m_overlapped_connect) {
        CloseHandle(H(m_stop_event));
        m_stop_event = nullptr;
        CloseHandle(H(m_connect_event));
        m_connect_event = nullptr;
        return false;
    }

    ZeroMemory(m_overlapped_connect, sizeof(OVERLAPPED));
    ov(m_overlapped_connect)->hEvent = m_connect_event;

    SECURITY_ATTRIBUTES sa = {0};

    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.lpSecurityDescriptor = sd.sd;
    sa.bInheritHandle = FALSE;

    // PIPE_REJECT_REMOTE_CLIENTS is a pipe-mode flag: a client reaching the name over SMB is
    // refused by the kernel. It belongs with the other creation flags, so that every instance
    // of the name is created with it.
    const DWORD pipe_mode = pipeModeFlags(m_mode)
        | (m_local_only ? PIPE_REJECT_REMOTE_CLIENTS : 0);

    // FILE_FLAG_FIRST_PIPE_INSTANCE: this is the create that claims the name. A second server
    // - in this process or in another one - fails right here instead of quietly adding
    // instances to a name that is already being served. The instances created later, for the
    // next connection, must not carry the flag: by then the name exists because of this one.
    m_pipe = as_winhandle(CreateNamedPipeA(
        m_name.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,  // Enable overlapped I/O
        pipe_mode,
        m_client_limit + 1,
        static_cast<DWORD>(m_buffer_size), static_cast<DWORD>(m_buffer_size),
        NMPWAIT_USE_DEFAULT_WAIT,
        sd.sd ? &sa : nullptr
    ));
    const DWORD create_error = GetLastError();

    if (!is_open(m_pipe)) {
        m_last_error = withSystemError("CreateNamedPipeA failed", create_error);
        delete ov(m_overlapped_connect);
        m_overlapped_connect = nullptr;
        CloseHandle(H(m_connect_event));
        m_connect_event = nullptr;
        CloseHandle(H(m_stop_event));
        m_stop_event = nullptr;
        return false;
    }

    // Initiate first async connect
    BOOL connectResult = ConnectNamedPipe(H(m_pipe), ov(m_overlapped_connect));
    if (connectResult) {
        SetEvent(H(m_connect_event));
    } else {
        DWORD dwError = GetLastError();
        if (dwError != ERROR_IO_PENDING && dwError != ERROR_PIPE_CONNECTED) {
            m_last_error = withSystemError("ConnectNamedPipe failed", dwError);
            CloseHandle(H(m_pipe));
            m_pipe = nullptr;
            delete ov(m_overlapped_connect);
            m_overlapped_connect = nullptr;
            CloseHandle(H(m_connect_event));
            m_connect_event = nullptr;
            CloseHandle(H(m_stop_event));
            m_stop_event = nullptr;
            return false;
        }
        // A client can connect between CreateNamedPipe and ConnectNamedPipe.
        // In that case Windows doesn't signal the overlapped event for us.
        if (dwError == ERROR_PIPE_CONNECTED) SetEvent(H(m_connect_event));
    }

    return true;
}

server_client server::queryNextConnection()
{
    if (!is_open(m_connect_event)) {
        return server_client(as_winhandle(INVALID_HANDLE_VALUE), m_buffer_size, m_mode, nullptr);
    }

    // Check if the connect event is signaled (connection completed)
    DWORD dwWaitResult = WaitForSingleObject(H(m_connect_event), 0);
    
    if (dwWaitResult != WAIT_OBJECT_0) {
        // No pending connection ready
        return server_client(nullptr, m_buffer_size, m_mode, nullptr);
    }

    // Connection is ready - prepare to return it to caller
    winhandle_t hConnectedPipe = m_pipe;

    // The connection gets its own handle to the stop event, so that stop() reaches every worker
    // that is waiting on a connection this server handed out - without the server keeping a
    // registry of them, and without a worker outliving the server's own handle.
    winhandle_t cancel_event = nullptr;
    if (is_open(m_stop_event)) {
        HANDLE duplicate = nullptr;
        if (DuplicateHandle(GetCurrentProcess(), H(m_stop_event), GetCurrentProcess(), &duplicate,
                            0, FALSE, DUPLICATE_SAME_ACCESS)) {
            cancel_event = as_winhandle(duplicate);
        }
    }

    // Create new pipe instance for next connection
    ResetEvent(H(m_connect_event));

    std::string sd_error;
    local_sd sd{ m_permissions.getSecurityDescriptor(&sd_error) };
    if (sd.sd == nullptr && m_permissions.requiresSecurityDescriptor()) {
        // Creating this instance with the process default instead would leave one name served
        // under two different DACLs. Keep no listener: the connection that was just accepted is
        // still handed out, and lastError() says why the next one cannot be accepted.
        m_pipe = nullptr;   // the accepted handle now belongs to that connection
        m_last_error = "cannot build the security descriptor: " + sd_error;
        return server_client(hConnectedPipe, m_buffer_size, m_mode, cancel_event);
    }

    SECURITY_ATTRIBUTES sa = {0};
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.lpSecurityDescriptor = sd.sd;
    sa.bInheritHandle = FALSE;

    // The same pipe-mode flags as the instance start() created, local-only included.
    const DWORD pipe_mode = pipeModeFlags(m_mode)
        | (m_local_only ? PIPE_REJECT_REMOTE_CLIENTS : 0);

    m_pipe = as_winhandle(CreateNamedPipeA(
        m_name.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
        pipe_mode,
        m_client_limit + 1,
        static_cast<DWORD>(m_buffer_size), static_cast<DWORD>(m_buffer_size),
        NMPWAIT_USE_DEFAULT_WAIT,
        sd.sd ? &sa : nullptr
    ));
    const DWORD create_error = GetLastError();

    if (!is_open(m_pipe)) {
        m_last_error = withSystemError("CreateNamedPipeA failed", create_error);
        return server_client(hConnectedPipe, m_buffer_size, m_mode, cancel_event);
    }

    // Initiate async connect on new pipe instance
    BOOL connectResult = ConnectNamedPipe(H(m_pipe), ov(m_overlapped_connect));
    if (connectResult) {
        SetEvent(H(m_connect_event));
    } else {
        DWORD dwError = GetLastError();
        if (dwError == ERROR_PIPE_CONNECTED) {
            SetEvent(H(m_connect_event));
        } else if (dwError != ERROR_IO_PENDING) {
            // Connection initiation failed, but return the established connection anyway
            m_last_error = withSystemError("ConnectNamedPipe failed", dwError);
            CloseHandle(H(m_pipe));
            m_pipe = nullptr;
        }
    }

    return server_client(hConnectedPipe, m_buffer_size, m_mode, cancel_event);
}

bool server::hasPendingConnection() const
{
    if (!is_open(m_connect_event)) {
        return false;
    }

    // Check if connect event is signaled (non-blocking)
    DWORD dwWaitResult = WaitForSingleObject(H(m_connect_event), 0);
    return (dwWaitResult == WAIT_OBJECT_0);
}

bool server::waitForNextConnection(std::chrono::milliseconds timeout) const
{
    if (!is_open(m_connect_event)) {
        return false;
    }

    if (!is_open(m_stop_event)) {
        return false;
    }

    // Wait for either connect event or stop event
    HANDLE events[2] = { m_connect_event, m_stop_event };
    DWORD dwWaitResult = WaitForMultipleObjects(2, events, FALSE, static_cast<DWORD>(timeout.count()));
    
    // WAIT_OBJECT_0 means connect event signaled
    // WAIT_OBJECT_0 + 1 means stop event signaled
    return (dwWaitResult == WAIT_OBJECT_0);
}

void server::setBufferSize(size_t size)
{
    if(is_open(m_pipe)) {
        throw std::runtime_error("Cannot change buffer size while server is active");
    }
    m_buffer_size = size;
}

size_t server::bufferSize() const
{
    return m_buffer_size;
}

void server::setPermissions(const permissions &permissions)
{
    if(is_open(m_pipe)) {
        throw std::runtime_error("Cannot change permissions while server is active");
    }
    m_permissions = permissions;
}

permissions server::getPermissions() const
{
    return m_permissions;
}

void server::setLocalOnly(bool local_only)
{
    if (is_open(m_pipe)) {
        throw std::runtime_error("Cannot change the local-only setting while server is active");
    }
    m_local_only = local_only;
}

bool server::localOnly() const
{
    return m_local_only;
}

std::string server::lastError() const
{
    return m_last_error;
}

void server::setPipeMode(mode pipe_mode)
{
    if(is_open(m_pipe)) {
        throw std::runtime_error("Cannot change pipe mode while server is active");
    }
    m_mode = pipe_mode;
}

mode server::getPipeMode() const
{
    return m_mode;
}

void server::setClientLimit(int limit)
{
    if(is_open(m_pipe)) {
        throw std::runtime_error("Cannot change the client limit while server is active");
    }

    // The extra +1 slot is reserved for the brief overlap during queryNextConnection(), where
    // the just-accepted handle and the new listening handle exist at the same time, so
    // maximumClientLimit is the largest limit that still fits in Windows' 255 instances.
    if (limit <= 0 || limit > maximumClientLimit) {
        throw std::out_of_range("Client limit must be between 1 and maximumClientLimit (254)");
    }

    m_client_limit = limit;
}

int server::clientLimit() const
{
    return m_client_limit;
}

bool server::stop()
{
    m_stopped = true;

    // Signal the stop event to unblock waiting threads, and to release the connections this
    // server handed out: they hold a copy of this event and watch it while they wait.
    if (is_open(m_stop_event)) {
        SetEvent(m_stop_event);
    }

    // Cancel any pending I/O operations
    if (is_open(m_pipe)) {
        CancelIoEx(H(m_pipe), nullptr);
    }

    return true;
}

bool server::cleanup()
{
    // Cancel pending operations and close main pipe
    if (is_open(m_pipe)) {
        CancelIoEx(H(m_pipe), nullptr);

        // The connect still holds the OVERLAPPED and the connect event, and CancelIoEx does not
        // wait for it to let go of them. Wait for that operation before anything is deleted.
        if (m_overlapped_connect) {
            DWORD dropped = 0;
            GetOverlappedResult(H(m_pipe), ov(m_overlapped_connect), &dropped, TRUE);
        }

        CloseHandle(H(m_pipe));
        m_pipe = nullptr;
    }

    // Clean up overlapped structure
    if (m_overlapped_connect) {
        delete ov(m_overlapped_connect);
        m_overlapped_connect = nullptr;
    }

    // Close connect event
    if (is_open(m_connect_event)) {
        CloseHandle(H(m_connect_event));
        m_connect_event = nullptr;
    }

    // Close stop event
    if (is_open(m_stop_event)) {
        CloseHandle(H(m_stop_event));
        m_stop_event = nullptr;
    }

    return true;
}

bool server::active() const
{
    return (is_open(m_pipe));
}

bool server::stopped() const
{
    return m_stopped;
}

// Client

client::client(const std::string& name)
    : m_name(name),
      m_pipe(nullptr),
      m_cancel_event(as_winhandle(CreateEventA(nullptr, TRUE, FALSE, nullptr)))
{
}

client::~client()
{
    reset();

    if (is_open(m_cancel_event)) {
        CloseHandle(H(m_cancel_event));
        m_cancel_event = nullptr;
    }
}

client::client(client&& another)
    : m_name(another.m_name),
      m_pipe(another.m_pipe),
      m_cancel_event(another.m_cancel_event),
      m_read_buffer(std::move(another.m_read_buffer)),
      m_broken(another.m_broken),
      m_throw_on_broken(another.m_throw_on_broken),
      m_message_incomplete(another.m_message_incomplete),
      m_mode(another.m_mode),
      m_buffer_size(another.m_buffer_size)
{
    another.m_pipe = nullptr;
    another.m_cancel_event = nullptr;
}

client& client::operator=(client&& another)
{
    if (this != &another) {
        reset();
        m_name = another.m_name;
        m_pipe = another.m_pipe;
        m_cancel_event = another.m_cancel_event;
        m_read_buffer = std::move(another.m_read_buffer);
        m_broken = another.m_broken;
        m_throw_on_broken = another.m_throw_on_broken;
        m_message_incomplete = another.m_message_incomplete;
        m_mode = another.m_mode;
        m_buffer_size = another.m_buffer_size;
        another.m_pipe = nullptr;
        another.m_cancel_event = nullptr;
    }
    return *this;
}

bool client::connect(std::chrono::milliseconds timeout)
{
    if (is_open(m_pipe)) {
        return true; // Already connected
    }

    const bool infiniteWait = (timeout.count() < 0);
    auto deadline = std::chrono::steady_clock::now() + timeout;
    constexpr auto retry_interval = std::chrono::milliseconds(100);

    // Loop until timeout, trying to connect
    while (true) {
        if (cancelled()) {
            return false;
        }

        // Try to open the pipe
        m_pipe = as_winhandle(CreateFileA(
            m_name.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,  // No share access
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,  // Support overlapped I/O
            nullptr
        ));

        if (is_open(m_pipe)) {
            // Detect the server's pipe mode so read/readAll behave correctly
            DWORD pipeFlags = 0;
            if (GetNamedPipeInfo(H(m_pipe), &pipeFlags, nullptr, nullptr, nullptr)) {
                m_mode = (pipeFlags & PIPE_TYPE_MESSAGE) ? mode::Message : mode::Byte;
            }

            // Ensure this handle reads in the intended mode (especially important for Message).
            if (!applyPipeReadMode(m_pipe, m_mode)) {
                CloseHandle(H(m_pipe));
                m_pipe = nullptr;
                return false;
            }
            return true; // Successfully connected
        }

        auto now = std::chrono::steady_clock::now();
        if (!infiniteWait && now >= deadline) {
            return false;
        }

        // Handle expected transient errors while waiting for server/instance
        DWORD dwError = GetLastError();
        if (dwError == ERROR_FILE_NOT_FOUND) {
            auto sleepTime = retry_interval;
            if (!infiniteWait) {
                auto remain = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
                if (remain <= std::chrono::milliseconds(0)) {
                    return false;
                }
                sleepTime = (std::min)(sleepTime, remain);
            }
            std::this_thread::sleep_for(sleepTime);
            continue;
        }

        if (dwError == ERROR_PIPE_BUSY) {
            DWORD waitMs = 100;
            if (infiniteWait) {
                waitMs = NMPWAIT_WAIT_FOREVER;
            } else {
                auto remain = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
                if (remain <= std::chrono::milliseconds(0)) {
                    return false;
                }
                waitMs = static_cast<DWORD>((std::min)(remain, std::chrono::milliseconds(100)).count());
            }

            if (WaitNamedPipeA(m_name.c_str(), waitMs)) {
                continue;
            }

            DWORD waitError = GetLastError();
            if (waitError == ERROR_SEM_TIMEOUT || waitError == ERROR_FILE_NOT_FOUND || waitError == ERROR_PIPE_BUSY) {
                continue;
            }

            return false;
        }

        // Non-retriable error
        return false;
    }
}

bool client::waitForConnection(std::chrono::milliseconds timeout)
{
    return connect(timeout);
}

bool client::serverExists() const
{
    if (WaitNamedPipeA(m_name.c_str(), 0)) {
        return true;
    }

    DWORD err = GetLastError();
    if (err == ERROR_FILE_NOT_FOUND || err == ERROR_BAD_PATHNAME) {
        return false;
    }

    return true;
}

mode client::pipeMode() const
{
    return m_mode;
}

void client::setPipeMode(mode pipe_mode)
{
    m_mode = pipe_mode;

    if (is_open(m_pipe)) {
        applyPipeReadMode(m_pipe, m_mode);
    }
}

bool client::valid()
{
    return (is_open(m_pipe) && !m_broken);
}

bool client::broken() const
{
    return m_broken;
}

void client::setThrowOnBroken(bool enabled)
{
    m_throw_on_broken = enabled;
}

bool client::throwOnBroken() const
{
    return m_throw_on_broken;
}

void client::cancel()
{
    if (is_open(m_cancel_event)) {
        SetEvent(H(m_cancel_event));
    }
}

bool client::cancelled() const
{
    return cancel_signalled(m_cancel_event, nullptr);
}

size_t client::appendCancelEvents(void** waits, size_t count) const
{
    return append_cancel_events(m_cancel_event, nullptr, waits, static_cast<DWORD>(count));
}

bool client::readable()
{
    return available() > 0;
}

bool client::waitForReadyRead(std::chrono::milliseconds timeout)
{
    if (!is_open(m_pipe)) {
        return false;
    }

    // Being asked to stop wins over data that is already waiting.
    if (cancelled()) {
        return false;
    }

    // Quick check: if buffer already has data, return immediately
    if (!m_read_buffer.empty()) {
        return true;
    }

    // Quick check: if pipe has data available, return immediately
    DWORD bytesAvailable = 0;
    if (PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
        if (bytesAvailable > 0) {
            return true;
        }
    } else if (isBrokenError(GetLastError())) {
        mark_broken(m_broken, m_throw_on_broken, GetLastError());
        return false;
    }

    // One path for both modes: an overlapped read brings the data into the buffer, and the wait
    // covers the timeout and both cancel events. Message mode used to poll every 5 ms instead so
    // that it never touched the pipe - readAll() reassembles from the buffer, so it may.

    // Create an event for overlapped read
    HANDLE hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!hEvent || hEvent == INVALID_HANDLE_VALUE) {
        return false;
    }

    OVERLAPPED overlapped = {};
    ZeroMemory(&overlapped, sizeof(OVERLAPPED));
    overlapped.hEvent = hEvent;

    // Prepare buffer for reading
    scl2::bytearray tempBuffer;
    tempBuffer.resize(m_buffer_size);
    DWORD bytesRead = 0;

    // Initiate overlapped read
    BOOL readResult = ReadFile(H(m_pipe), tempBuffer.data(), static_cast<DWORD>(m_buffer_size), &bytesRead, &overlapped);
    
    // Wait for the read to complete, or for this connection to be cancelled. A cancel and a
    // timeout land in the same place below: the operation is dropped and false is answered.
    HANDLE waits[3] = { hEvent, nullptr, nullptr };
    const DWORD wait_count = static_cast<DWORD>(appendCancelEvents(waits, 1));

    DWORD dwTimeout = (timeout.count() < 0) ? INFINITE : static_cast<DWORD>(timeout.count());
    
    if (!readResult) {
        DWORD dwError = GetLastError();
        if (dwError == ERROR_IO_PENDING) {
            // Operation is pending, wait for it
            DWORD dwWaitResult = WaitForMultipleObjects(wait_count, waits, FALSE, dwTimeout);
            
            if (dwWaitResult == WAIT_OBJECT_0) {
                // Get the result
                DWORD gorErr = 0;
                if (GetOverlappedResult(H(m_pipe), &overlapped, &bytesRead, FALSE)) {
                    gorErr = 0;
                } else {
                    gorErr = GetLastError();
                }
                // ERROR_MORE_DATA: buffer too small for message, but data was written - treat as success
                if (bytesRead > 0 && (gorErr == 0 || gorErr == ERROR_MORE_DATA)) {
                    tempBuffer.resize(bytesRead);
                    m_read_buffer.append(tempBuffer.data(), bytesRead);
                    m_message_incomplete = (gorErr == ERROR_MORE_DATA);
                    CloseHandle(hEvent);
                    return true;
                }
                if (gorErr != 0 && gorErr != ERROR_MORE_DATA) {
                    if (isBrokenError(gorErr)) mark_broken(m_broken, m_throw_on_broken, gorErr);
                }
            }
            
            // Giving up does not throw away what arrived: the read may have completed just
            // before, and those bytes are already out of the pipe.
            DWORD arrived = 0;
            DWORD arrivalError = 0;
            if (!GetOverlappedResult(H(m_pipe), &overlapped, &arrived, FALSE)) {
                arrivalError = GetLastError();
            }
            if (arrived > 0 && (arrivalError == 0 || arrivalError == ERROR_MORE_DATA)) {
                tempBuffer.resize(arrived);
                m_read_buffer.append(tempBuffer.data(), arrived);
                m_message_incomplete = (arrivalError == ERROR_MORE_DATA);
            }

            // Timeout, cancel or error - the read is dropped either way.
            CancelIoEx(H(m_pipe), &overlapped);

            // CancelIoEx only marks the operation, it does not wait for it. The kernel keeps
            // writing into the OVERLAPPED, the event and the buffer until it is done, so wait
            // here, before all three go away with this stack frame.
            DWORD dropped = 0;
            GetOverlappedResult(H(m_pipe), &overlapped, &dropped, TRUE);

            CloseHandle(hEvent);
            return false;
        } else if (dwError == ERROR_MORE_DATA) {
            // **A message longer than the buffer is not an error, it is data.** In message mode an
            // overlapped ReadFile whose message does not fit answers *immediately* with
            // ERROR_MORE_DATA: the first m_buffer_size bytes have been taken out of the pipe and the
            // rest is still there. Returning false here threw those bytes away and told the caller
            // there was nothing -- and because it only happens when the peer answered fast enough for
            // the read to complete at once, it was a race: a 5472-byte reply against a 4 KiB buffer
            // failed about one time in eight, which reads like a flaky connection rather than a
            // dropped message.
            //
            // The pending path above has always handled this case; this is the same case arriving
            // synchronously, so it is handled the same way.
            DWORD got = bytesRead;
            if (!GetOverlappedResult(H(m_pipe), &overlapped, &got, FALSE) &&
                GetLastError() != ERROR_MORE_DATA) {
                CloseHandle(hEvent);
                return false;
            }
            if (got > 0) {
                tempBuffer.resize(got);
                m_read_buffer.append(tempBuffer.data(), got);
                m_message_incomplete = true;
                CloseHandle(hEvent);
                return true;
            }
            CloseHandle(hEvent);
            return false;
        } else {
            // Immediate error
            if (isBrokenError(dwError)) mark_broken(m_broken, m_throw_on_broken, dwError);
            CloseHandle(hEvent);
            return false;
        }
    }

    // ReadFile succeeded immediately
    // Even for immediate success in overlapped mode, use GetOverlappedResult for accurate bytesRead
    {
        DWORD gorErr = 0;
        if (!GetOverlappedResult(H(m_pipe), &overlapped, &bytesRead, FALSE)) {
            gorErr = GetLastError();
        }
        if (bytesRead > 0 && (gorErr == 0 || gorErr == ERROR_MORE_DATA)) {
            tempBuffer.resize(bytesRead);
            m_read_buffer.append(tempBuffer.data(), bytesRead);
            m_message_incomplete = (gorErr == ERROR_MORE_DATA);
            CloseHandle(hEvent);
            return true;
        }
        if (gorErr != 0 && gorErr != ERROR_MORE_DATA) {
            if (isBrokenError(gorErr)) mark_broken(m_broken, m_throw_on_broken, gorErr);
        }
    }
    
    CloseHandle(hEvent);
    return false;
}

size_t client::available()
{
    if (!is_open(m_pipe)) {
        return m_read_buffer.size();
    }

    DWORD bytesAvailable = 0;
    if (PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
        return m_read_buffer.size() + bytesAvailable;
    }

    // The only reason this can fail is that the connection is gone, so even a plain look
    // records it.
    const DWORD error = GetLastError();
    if (isBrokenError(error)) {
        mark_broken(m_broken, m_throw_on_broken, error);
    }
    return m_read_buffer.size();
}

scl2::bytearray client::read(size_t bytes)
{
    if (!is_open(m_pipe)) {
        return scl2::bytearray();
    }

    // In Message mode, read() is intentionally disabled:
    // a partial read would silently discard the rest of the message.
    // Call readAll() to consume a complete message.
    if (m_mode == mode::Message) {
        return scl2::bytearray();
    }

    scl2::bytearray result;
    
    // First, read from internal buffer
    if (!m_read_buffer.empty()) {
        size_t fromBuffer = (std::min)(bytes, m_read_buffer.size());
        result.append(m_read_buffer.data(), fromBuffer);
        
        // Remove consumed bytes from buffer
        if (fromBuffer < m_read_buffer.size()) {
            scl2::bytearray remaining(m_read_buffer.data() + fromBuffer, m_read_buffer.size() - fromBuffer);
            m_read_buffer = remaining;
        } else {
            m_read_buffer.clear();
        }
        
        bytes -= fromBuffer;
        
        if (bytes == 0) {
            return result;
        }
    }

    // Then read from pipe
    DWORD bytesRead = 0;
    DWORD ioError = 0;
    scl2::bytearray buffer;
    buffer.resize(bytes);

    if (!overlapped_transfer(false, H(m_pipe), buffer.data(), static_cast<DWORD>(bytes), bytesRead, ioError)) {
        if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
        return result;
    }

    if (bytesRead > 0) {
        buffer.resize(bytesRead);
        result.append(buffer.data(), bytesRead);
    }

    return result;
}

scl2::bytearray client::readAll()
{
    if (!is_open(m_pipe)) {
        scl2::bytearray result = m_read_buffer;
        m_read_buffer.clear();
        return result;
    }

    scl2::bytearray result;
    
    // First, get buffered data (applies to all modes)
    if (!m_read_buffer.empty()) {
        result = m_read_buffer;
        m_read_buffer.clear();
    }

    if (m_mode == mode::Message || m_mode == mode::MessageChunk) {
        // A wait may have pulled a whole message in already, and then there is nothing left to
        // read - reading on would block until the next message arrives.
        if (!result.empty() && !m_message_incomplete) {
            return result;
        }

        // Loop until one complete message is consumed
        while (true) {
            scl2::bytearray chunk;
            chunk.resize(m_buffer_size);
            DWORD bytesRead = 0;
            DWORD ioError = 0;
            const bool ok = overlapped_transfer(false, H(m_pipe), chunk.data(),
                                                static_cast<DWORD>(m_buffer_size), bytesRead, ioError);
            if (bytesRead > 0) {
                chunk.resize(bytesRead);
                result.append(chunk.data(), bytesRead);
            }
            if (ok) {
                m_message_incomplete = false;
                break;
            }
            if (ioError == ERROR_MORE_DATA) {
                m_message_incomplete = true;
                continue;
            }
            if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
            break;
        }
        return result;
    }

    // Byte mode: drain all currently available data
    DWORD bytesAvailable = 0;
    if (!PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
        if (isBrokenError(GetLastError())) mark_broken(m_broken, m_throw_on_broken, GetLastError());
        return result;
    }

    while (bytesAvailable > 0) {
        DWORD toRead = static_cast<DWORD>((bytesAvailable > m_buffer_size) ? m_buffer_size : bytesAvailable);
        scl2::bytearray buffer;
        buffer.resize(toRead);
        DWORD bytesRead = 0;
        
        DWORD ioError = 0;
        if (!overlapped_transfer(false, H(m_pipe), buffer.data(), toRead, bytesRead, ioError)) {
            if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
            break;
        }

        if (bytesRead == 0) {
            // A blocking read that answers with nothing means the other end closed.
            mark_broken(m_broken, m_throw_on_broken, ERROR_BROKEN_PIPE);
            break;
        }

        buffer.resize(bytesRead);
        result.append(buffer.data(), bytesRead);

        if (!PeekNamedPipe(H(m_pipe), nullptr, 0, nullptr, &bytesAvailable, nullptr)) {
            if (isBrokenError(GetLastError())) mark_broken(m_broken, m_throw_on_broken, GetLastError());
            break;
        }
    }

    return result;
}

size_t client::write(const scl2::bytearray& data)
{
    if (!is_open(m_pipe)) {
        return 0;
    }

    DWORD bytesWritten = 0;
    DWORD ioError = 0;
    if (!overlapped_transfer(true, H(m_pipe), data.data(), DWORD(data.size()), bytesWritten, ioError)) {
        if (isBrokenError(ioError)) mark_broken(m_broken, m_throw_on_broken, ioError);
        return 0;
    }

    return bytesWritten;
}

bool client::waitForFinished(std::chrono::milliseconds timeout)
{
    if (!is_open(m_pipe)) {
        return false;
    }

    DWORD error = 0;
    const bool finished = flush_pipe(m_pipe, timeout, m_cancel_event, nullptr, &error);
    if (isBrokenError(error)) {
        mark_broken(m_broken, m_throw_on_broken, error);
    }
    return finished;
}

#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable: 4996)  // the acknowledge helpers are deprecated
#endif

bool client::acknowledge()
{
    scl2::bytearray ack;
    ack.append(acknowledge_token);
    return write(ack) == 1;
}

bool client::waitForAcknowledged(std::chrono::milliseconds timeout)
{
    if (!waitForReadyRead(timeout)) {
        return false;
    }

    scl2::bytearray data = readAll();
    return data.size() == 1 && data.data()[0] == acknowledge_token;
}

#if defined(_MSC_VER)
    #pragma warning(pop)
#endif

bool client::close()
{
    const bool was_open = is_open(m_pipe);
    reset();
    return was_open;
}

bool client::reset()
{
    if (is_open(m_pipe)) {
        CloseHandle(H(m_pipe));
        m_pipe = nullptr;
    }

    // A cancel belongs to the connection, so dropping the connection drops it too. The event
    // itself stays: a client can connect again after a reset.
    if (is_open(m_cancel_event)) {
        ResetEvent(H(m_cancel_event));
    }

    m_message_incomplete = false;   // a released connection has no message in progress
    return true;
}

} // namespace scl2::pipe

#endif  // SCL2_PIPE_SUPPORTED
