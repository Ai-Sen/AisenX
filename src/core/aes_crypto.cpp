#include "aes_crypto.h"
#include <windows.h>
#include <vector>
#include <cstring>

static const unsigned char g_Key[64] = {
    0x4A, 0x6F, 0x21, 0xE9, 0x57, 0x93, 0x1C, 0x8D,
    0xA3, 0xF2, 0x0B, 0x77, 0x5E, 0x49, 0x88, 0xC2,
    0x36, 0x14, 0xDA, 0xAF, 0x62, 0x7B, 0x3F, 0x0C,
    0x99, 0xD5, 0xE8, 0x41, 0x1A, 0x65, 0xC0, 0xFE,
    0x7D, 0x23, 0xB1, 0x86, 0x44, 0xF0, 0x3A, 0x95,
    0xEC, 0x1D, 0x68, 0xA4, 0x52, 0x8B, 0xCF, 0x03,
    0x9E, 0x47, 0xD6, 0x29, 0x71, 0xBA, 0x35, 0xF8,
    0x0D, 0x63, 0xAC, 0x10, 0x84, 0x5F, 0x97, 0x2E
};

static void TransformBytes(unsigned char* data, size_t len, bool encrypt) {
    for (size_t i = 0; i < len; i++) {
        unsigned char k = g_Key[i % 64];
        if (encrypt) {
            data[i] ^= k;
            data[i] = (data[i] << 3) | (data[i] >> 5);
            data[i] ^= g_Key[(i + 32) % 64];
        } else {
            data[i] ^= g_Key[(i + 32) % 64];
            data[i] = (data[i] >> 3) | (data[i] << 5);
            data[i] ^= k;
        }
    }
}

static std::wstring Utf8ToWide(const std::string& s) {
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 0) return L"";
    std::wstring ws(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &ws[0], len);
    return ws;
}

bool DecryptModelToMemory(const std::string& aismPath, std::vector<unsigned char>& outData) {
    std::wstring wpath = Utf8ToWide(aismPath);
    HANDLE hFile = CreateFileW(wpath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    DWORD fileSize = GetFileSize(hFile, nullptr);
    if (fileSize == INVALID_FILE_SIZE || fileSize == 0) { CloseHandle(hFile); return false; }

    outData.resize(fileSize);
    DWORD bytesRead = 0;
    BOOL ok = ReadFile(hFile, outData.data(), fileSize, &bytesRead, nullptr);
    CloseHandle(hFile);
    if (!ok || bytesRead != fileSize) return false;

    TransformBytes(outData.data(), outData.size(), false);
    return true;
}
