#include "windigisign.hpp"


#ifdef OS_WINDOWS
    #include <wintrust.h>
    #include <softpub.h>
#endif


namespace scl2 {

#ifdef OS_WINDOWS

bool windigisign::validate_file(const std::wstring& filepath)
{
    return verified_publisher(filepath).has_value();
}

std::optional<windigisign::publisher_key> windigisign::verified_publisher(const std::wstring& filepath)
{
    WINTRUST_FILE_INFO fileData = {sizeof(WINTRUST_FILE_INFO)};
    fileData.pcwszFilePath = filepath.c_str();

    WINTRUST_DATA winTrustData = {sizeof(WINTRUST_DATA)};
    winTrustData.dwUIChoice = WTD_UI_NONE;
    winTrustData.fdwRevocationChecks = WTD_REVOKE_NONE;
    winTrustData.dwUnionChoice = WTD_CHOICE_FILE;
    winTrustData.pFile = &fileData;
    winTrustData.dwStateAction = WTD_STATEACTION_VERIFY;

    GUID policyGuid = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    LONG status = WinVerifyTrust(nullptr, &policyGuid, &winTrustData);

    // Use the exact provider state that passed policy, never a second lookup
    // of a certificate by display name or a different embedded signature.
    std::optional<publisher_key> result;
    if (status == ERROR_SUCCESS && winTrustData.hWVTStateData) {
        auto provider = WTHelperProvDataFromStateData(winTrustData.hWVTStateData);
        auto signer = provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : nullptr;
        auto leaf = signer && signer->csCertChain && signer->pasCertChain
                  ? signer->pasCertChain[0].pCert : nullptr;
        BYTE* der = nullptr;
        DWORD length = 0;
        if (leaf && leaf->pCertInfo &&
            CryptEncodeObjectEx(X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO,
                                &leaf->pCertInfo->SubjectPublicKeyInfo,
                                CRYPT_ENCODE_ALLOC_FLAG, nullptr, &der, &length)) {
            publisher_key key{};
            DWORD size = static_cast<DWORD>(key.size());
            if (CryptHashCertificate2(L"SHA256", 0, nullptr, der, length, key.data(), &size)
                && size == key.size()) {
                result = key;
            }
            LocalFree(der);
        }
    }

    winTrustData.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &policyGuid, &winTrustData);

    return result;
}

#endif

} // namespace scl2
