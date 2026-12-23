// Checks the permission presets against the handles the server really created: what a DACL
// names, whether the instance made for the next connection carries the same one, and whether
// the local-only flag reaches both instances.

#include <pipe.hpp>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>

#if SCL2_PIPE_SUPPORTED

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <vector>

using namespace std::chrono_literals;

namespace {

std::string sidText(PSID sid)
{
    LPSTR text = nullptr;
    if (!ConvertSidToStringSidA(sid, &text)) return std::string();
    std::string result = text;
    LocalFree(text);
    return result;
}

std::string currentUserSid()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return std::string();

    DWORD needed = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
    std::vector<BYTE> buffer(needed);
    std::string result;
    if (GetTokenInformation(token, TokenUser, buffer.data(), needed, &needed)) {
        result = sidText(((TOKEN_USER*)buffer.data())->User.Sid);
    }
    CloseHandle(token);
    return result;
}

struct dacl_report {
    bool ok = false;
    int ace_count = 0;
    std::string trustee;
    DWORD mask = 0;
    std::string sddl;
};

// The DACL the pipe instance behind `pipe` was created with.
dacl_report inspectPipe(HANDLE pipe)
{
    dacl_report result;

    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetSecurityInfo(pipe, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION,
                        nullptr, nullptr, &dacl, nullptr, &sd) != ERROR_SUCCESS) {
        return result;
    }
    result.ok = true;

    LPSTR sddl = nullptr;
    if (ConvertSecurityDescriptorToStringSecurityDescriptorA(
            sd, SDDL_REVISION_1, DACL_SECURITY_INFORMATION, &sddl, nullptr)) {
        result.sddl = sddl;
        LocalFree(sddl);
    }

    if (dacl != nullptr) {
        result.ace_count = dacl->AceCount;
        LPVOID raw = nullptr;
        if (GetAce(dacl, 0, &raw) && ((ACE_HEADER*)raw)->AceType == ACCESS_ALLOWED_ACE_TYPE) {
            ACCESS_ALLOWED_ACE* ace = (ACCESS_ALLOWED_ACE*)raw;
            result.trustee = sidText((PSID)&ace->SidStart);
            result.mask = ace->Mask;
        }
    }

    LocalFree(sd);
    return result;
}

DWORD pipeFlags(HANDLE pipe)
{
    DWORD flags = 0;
    return GetNamedPipeInfo(pipe, &flags, nullptr, nullptr, nullptr) ? flags : 0;
}

std::string probeName(const char* suffix)
{
    return R"(\\.\pipe\scl2_test_)" + std::to_string(GetCurrentProcessId()) + "_" + suffix;
}

} // namespace

int main()
{
    const std::string user = currentUserSid();
    assert(!user.empty());

    // SameSID: one ACE for the current user, and a same-user client gets in.
    {
        const std::string name = probeName("samesid");
        scl2::pipe::server server(name, scl2::pipe::permission_preset::SameSID);
        assert(server.start());
        assert(server.lastError().empty());

        scl2::pipe::client first(name);
        assert(first.connect(2s));
        assert(server.waitForNextConnection(2s));
        scl2::pipe::server_client accepted = server.queryNextConnection();
        assert(accepted.valid());

        first.write(scl2::bytearray("ping"));
        assert(accepted.waitForReadyRead(2s));
        const scl2::bytearray got = accepted.readAll();
        assert(std::string((const char*)got.data(), got.size()) == "ping");

        const dacl_report first_dacl = inspectPipe((HANDLE)accepted.nativeHandle());
        std::printf("SameSID DACL: %s\n", first_dacl.sddl.c_str());
        assert(first_dacl.ok);
        assert(first_dacl.ace_count == 1);
        assert(first_dacl.trustee == user);
        // SetEntriesInAcl expands GENERIC_READ / GENERIC_WRITE into specific rights.
        assert((first_dacl.mask & FILE_READ_DATA) != 0);
        assert((first_dacl.mask & FILE_WRITE_DATA) != 0);

        // The instance made by queryNextConnection() has to be created with the same DACL.
        scl2::pipe::client second(name);
        assert(second.connect(2s));
        assert(server.waitForNextConnection(2s));
        scl2::pipe::server_client accepted2 = server.queryNextConnection();
        assert(accepted2.valid());

        const dacl_report second_dacl = inspectPipe((HANDLE)accepted2.nativeHandle());
        std::printf("next-instance DACL: %s\n", second_dacl.sddl.c_str());
        assert(second_dacl.ok);
        assert(second_dacl.sddl == first_dacl.sddl);
        assert(server.lastError().empty());
    }

    // Present but not the same user: the Everyone preset names a different trustee, so the
    // SameSID check above really compares against something.
    {
        const std::string name = probeName("everyone");
        scl2::pipe::server server(name, scl2::pipe::permission_preset::Everyone);
        assert(server.start());

        scl2::pipe::client probe(name);
        assert(probe.connect(2s));
        assert(server.waitForNextConnection(2s));
        scl2::pipe::server_client accepted = server.queryNextConnection();
        assert(accepted.valid());

        const dacl_report dacl = inspectPipe((HANDLE)accepted.nativeHandle());
        std::printf("Everyone DACL: %s\n", dacl.sddl.c_str());
        assert(dacl.trustee == "S-1-1-0");
        assert(dacl.trustee != user);
    }

    // The default preset asks for no descriptor, which is not a failure.
    {
        scl2::pipe::server server(probeName("default"), scl2::pipe::permission_preset::Default);
        assert(server.start());
        assert(server.lastError().empty());
    }

    // Local-only: applied to the first instance and to the one created for the next connection,
    // and it does not keep a client on this machine out.
    {
        const std::string plain_name = probeName("plain");
        scl2::pipe::server plain(plain_name, scl2::pipe::permission_preset::SameSID);
        assert(!plain.localOnly());
        assert(plain.start());

        scl2::pipe::client plain_client(plain_name);
        assert(plain_client.connect(2s));
        assert(plain.waitForNextConnection(2s));
        scl2::pipe::server_client plain_accepted = plain.queryNextConnection();
        assert((pipeFlags((HANDLE)plain_accepted.nativeHandle()) & PIPE_REJECT_REMOTE_CLIENTS) == 0);

        const std::string local_name = probeName("localonly");
        scl2::pipe::server local(local_name, scl2::pipe::permission_preset::SameSID);
        local.setLocalOnly(true);
        assert(local.localOnly());
        assert(local.start());
        assert(local.lastError().empty());

        scl2::pipe::client local_client(local_name);
        assert(local_client.connect(2s));
        assert(local.waitForNextConnection(2s));
        scl2::pipe::server_client local_accepted = local.queryNextConnection();
        assert(local_accepted.valid());
        const DWORD first_flags = pipeFlags((HANDLE)local_accepted.nativeHandle());
        std::printf("local-only flags: 0x%lx\n", (unsigned long)first_flags);
        assert((first_flags & PIPE_REJECT_REMOTE_CLIENTS) != 0);

        scl2::pipe::client local_client2(local_name);
        assert(local_client2.connect(2s));
        assert(local.waitForNextConnection(2s));
        scl2::pipe::server_client local_accepted2 = local.queryNextConnection();
        assert(local_accepted2.valid());
        const DWORD second_flags = pipeFlags((HANDLE)local_accepted2.nativeHandle());
        std::printf("local-only flags, next instance: 0x%lx\n", (unsigned long)second_flags);
        assert((second_flags & PIPE_REJECT_REMOTE_CLIENTS) != 0);
        assert(second_flags == first_flags);
    }

    // It is a creation setting, like the others.
    {
        scl2::pipe::server server(probeName("setter"), scl2::pipe::permission_preset::SameSID);
        assert(server.start());
        bool threw = false;
        try {
            server.setLocalOnly(true);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        assert(threw);
    }

    std::printf("pipe permissions: all checks passed\n");
    return 0;
}

#else

int main()
{
    std::printf("pipe is not supported on this platform\n");
    return 0;
}

#endif
