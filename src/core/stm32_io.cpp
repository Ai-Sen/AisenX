#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <setupapi.h>
#include <initguid.h>
#include <devpkey.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <mutex>

#include "stm32_io.h"

static HANDLE g_hSTM32 = INVALID_HANDLE_VALUE;
static HANDLE g_hHID = INVALID_HANDLE_VALUE;
static bool g_useHID = false;
static std::mutex g_stm32Mutex;

static std::lock_guard<std::mutex> STM32Lock()
{
    return std::lock_guard<std::mutex>(g_stm32Mutex);
}

static std::wstring GetExeDir()
{
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    WCHAR* lastSlash = wcsrchr(path, L'\\');
    if (lastSlash) *(lastSlash + 1) = L'\0';
    return std::wstring(path);
}

static const GUID GUID_DEVINTERFACE_PORTS =
    {0x86E0D1E0, 0x8089, 0x11D0, {0x9C, 0xE4, 0x08, 0x00, 0x3E, 0x30, 0x1F, 0x73}};

static void STM32_CloseInternal();
static void STM32_HID_CloseInternal();
static bool STM32_HID_OpenInternal();
static bool STM32_OpenInternal(const char* portName);

static bool WriteLineInternal(const char* line)
{
    if (g_hSTM32 == INVALID_HANDLE_VALUE) return false;
    DWORD written;
    char buf[256];
    int len = snprintf(buf, sizeof(buf), "%s\r\n", line);
    if (!WriteFile(g_hSTM32, buf, len, &written, nullptr) || written != (DWORD)len) {
        return false;
    }
    return true;
}

static bool HIDSendCmdInternal(const char* cmd)
{
    if (g_hHID == INVALID_HANDLE_VALUE) return false;

    uint8_t report[64];
    memset(report, 0, sizeof(report));
    report[0] = 4;

    size_t cmdLen = strlen(cmd);
    if (cmdLen > 62) cmdLen = 62;
    memcpy(&report[1], cmd, cmdLen);

    DWORD written = 0;
    if (!WriteFile(g_hHID, report, sizeof(report), &written, nullptr) || written == 0) {
        return false;
    }
    return true;
}

static bool SendCmdInternal(const char* cmd)
{
    if (g_useHID) {
        return HIDSendCmdInternal(cmd);
    } else {
        return WriteLineInternal(cmd);
    }
}

static void CloseOnFailureInternal()
{
    if (g_useHID) {
        STM32_HID_CloseInternal();
    } else {
        STM32_CloseInternal();
    }
}

static void STM32_CloseInternal()
{
    if (g_hSTM32 != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hSTM32);
        g_hSTM32 = INVALID_HANDLE_VALUE;
    }
}

static bool STM32_IsOpenInternal()
{
    if (g_useHID) return g_hHID != INVALID_HANDLE_VALUE;
    return g_hSTM32 != INVALID_HANDLE_VALUE;
}

static void STM32_HID_CloseInternal()
{
    if (g_hHID != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hHID);
        g_hHID = INVALID_HANDLE_VALUE;
    }
    g_useHID = false;
}

static bool STM32_HID_IsOpenInternal()
{
    return g_hHID != INVALID_HANDLE_VALUE;
}

static void STM32_SendRawInternal(const char* cmd)
{
    SendCmdInternal(cmd);
}

std::string STM32_FindComPortByVidPid()
{
    HDEVINFO hDevInfo = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_PORTS, nullptr, nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hDevInfo == INVALID_HANDLE_VALUE) return "";

    SP_DEVINFO_DATA devInfo = {};
    devInfo.cbSize = sizeof(SP_DEVINFO_DATA);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(hDevInfo, i, &devInfo); i++) {
        WCHAR hwIdBuf[512] = {};
        if (!SetupDiGetDeviceRegistryPropertyW(hDevInfo, &devInfo, SPDRP_HARDWAREID,
            nullptr, (PBYTE)hwIdBuf, sizeof(hwIdBuf), nullptr))
            continue;

        std::wstring hwId(hwIdBuf);
        bool match = false;
        if (hwId.find(L"VID_0483") != std::wstring::npos &&
            hwId.find(L"PID_5740") != std::wstring::npos)
            match = true;
        if (hwId.find(L"VID_1EAF") != std::wstring::npos &&
            hwId.find(L"PID_0003") != std::wstring::npos)
            match = true;

        if (!match) continue;

        HKEY hKey = SetupDiOpenDevRegKey(hDevInfo, &devInfo, DICS_FLAG_GLOBAL,
            0, DIREG_DEV, KEY_READ);
        if (hKey == INVALID_HANDLE_VALUE) continue;

        WCHAR portNameBuf[256] = {};
        DWORD portNameSize = sizeof(portNameBuf);
        DWORD type = 0;
        LONG result = RegQueryValueExW(hKey, L"PortName", nullptr, &type,
            (LPBYTE)portNameBuf, &portNameSize);
        RegCloseKey(hKey);

        if (result != ERROR_SUCCESS || type != REG_SZ) continue;

        std::wstring wsPort(portNameBuf);
        SetupDiDestroyDeviceInfoList(hDevInfo);
        return std::string(wsPort.begin(), wsPort.end());
    }

    SetupDiDestroyDeviceInfoList(hDevInfo);
    return "";
}

static std::string FindHIDDevicePath()
{
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO hDevInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hDevInfo == INVALID_HANDLE_VALUE) return "";

    SP_DEVICE_INTERFACE_DATA ifData = {};
    ifData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(hDevInfo, nullptr, &hidGuid, i, &ifData); i++) {
        DWORD requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailA(hDevInfo, &ifData, nullptr, 0, &requiredSize, nullptr);
        if (requiredSize == 0) continue;

        SP_DEVICE_INTERFACE_DETAIL_DATA_A* detail =
            (SP_DEVICE_INTERFACE_DETAIL_DATA_A*)malloc(requiredSize);
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);

        if (!SetupDiGetDeviceInterfaceDetailA(hDevInfo, &ifData, detail, requiredSize, nullptr, nullptr)) {
            free(detail);
            continue;
        }

        std::string path(detail->DevicePath);
        free(detail);

        HANDLE hDev = CreateFileA(path.c_str(), 0,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (hDev == INVALID_HANDLE_VALUE) continue;

        HIDD_ATTRIBUTES attr = {};
        attr.Size = sizeof(HIDD_ATTRIBUTES);
        if (!HidD_GetAttributes(hDev, &attr)) {
            CloseHandle(hDev);
            continue;
        }

        bool vidMatch = (attr.VendorID == 0x0483 && attr.ProductID == 0x5740) ||
                        (attr.VendorID == 0x1EAF && attr.ProductID == 0x0003);

        if (!vidMatch) {
            CloseHandle(hDev);
            continue;
        }

        PHIDP_PREPARSED_DATA prepData = nullptr;
        if (!HidD_GetPreparsedData(hDev, &prepData)) {
            CloseHandle(hDev);
            continue;
        }

        HIDP_CAPS caps;
        NTSTATUS status = HidP_GetCaps(prepData, &caps);
        HidD_FreePreparsedData(prepData);
        CloseHandle(hDev);

        if (status != HIDP_STATUS_SUCCESS) continue;

        if (caps.OutputReportByteLength >= 64) {
            SetupDiDestroyDeviceInfoList(hDevInfo);
            return path;
        }
    }

    SetupDiDestroyDeviceInfoList(hDevInfo);
    return "";
}

static bool STM32_OpenInternal(const char* portName)
{
    if (g_hSTM32 != INVALID_HANDLE_VALUE) STM32_CloseInternal();

    std::string fullPath = "\\\\.\\" + std::string(portName);
    g_hSTM32 = CreateFileA(fullPath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING,
        0, nullptr);

    if (g_hSTM32 == INVALID_HANDLE_VALUE) return false;

    DCB dcb = {};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(g_hSTM32, &dcb)) { STM32_CloseInternal(); return false; }
    dcb.BaudRate = CBR_115200;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    if (!SetCommState(g_hSTM32, &dcb)) { STM32_CloseInternal(); return false; }

    COMMTIMEOUTS to = {};
    to.ReadIntervalTimeout = 50;
    to.ReadTotalTimeoutConstant = 100;
    to.ReadTotalTimeoutMultiplier = 10;
    to.WriteTotalTimeoutConstant = 500;
    to.WriteTotalTimeoutMultiplier = 10;
    SetCommTimeouts(g_hSTM32, &to);

    PurgeComm(g_hSTM32, PURGE_RXCLEAR | PURGE_TXCLEAR);

    return true;
}

static bool STM32_HID_OpenInternal()
{
    if (g_hHID != INVALID_HANDLE_VALUE) return true;

    std::string path = FindHIDDevicePath();
    if (path.empty()) return false;

    g_hHID = CreateFileA(path.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);

    if (g_hHID == INVALID_HANDLE_VALUE) return false;

    g_useHID = true;
    return true;
}

static bool STM32_AutoConnectInternal()
{
    if (STM32_HID_IsOpenInternal()) return true;
    if (STM32_IsOpenInternal()) return true;

    if (STM32_HID_OpenInternal()) {
        STM32_SendRawInternal("RST");
        return true;
    }

    std::string port = STM32_FindComPortByVidPid();
    if (!port.empty()) {
        if (STM32_OpenInternal(port.c_str())) {
            g_useHID = false;
            STM32_SendRawInternal("RST");
            return true;
        }
    }

    for (int i = 1; i <= 32; i++) {
        char portName[16];
        snprintf(portName, sizeof(portName), "COM%d", i);
        if (STM32_OpenInternal(portName)) {
            g_useHID = false;
            return true;
        }
    }
    return false;
}

bool STM32_Open(const char* portName)
{
    auto lock = STM32Lock();
    return STM32_OpenInternal(portName);
}

void STM32_Close()
{
    auto lock = STM32Lock();
    STM32_CloseInternal();
}

void STM32_CloseAll()
{
    auto lock = STM32Lock();
    STM32_CloseInternal();
    STM32_HID_CloseInternal();
}

bool STM32_IsOpen()
{
    auto lock = STM32Lock();
    return STM32_IsOpenInternal();
}

bool STM32_HID_Open()
{
    auto lock = STM32Lock();
    return STM32_HID_OpenInternal();
}

void STM32_HID_Close()
{
    auto lock = STM32Lock();
    STM32_HID_CloseInternal();
}

bool STM32_HID_IsOpen()
{
    auto lock = STM32Lock();
    return STM32_HID_IsOpenInternal();
}

bool STM32_HID_SendReport(uint8_t reportId, const uint8_t* data, uint8_t len)
{
    auto lock = STM32Lock();
    if (g_hHID == INVALID_HANDLE_VALUE) return false;

    uint8_t report[64];
    memset(report, 0, sizeof(report));
    report[0] = reportId;
    if (len > 62) len = 62;
    memcpy(&report[1], data, len);

    DWORD written = 0;
    if (!WriteFile(g_hHID, report, sizeof(report), &written, nullptr) || written == 0) {
        STM32_HID_CloseInternal();
        return false;
    }
    return true;
}

bool STM32_AutoConnect()
{
    auto lock = STM32Lock();
    return STM32_AutoConnectInternal();
}

bool STM32_HealthCheck()
{
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;

    if (g_useHID) {
        if (g_hHID == INVALID_HANDLE_VALUE) return false;
        uint8_t report[64];
        memset(report, 0, sizeof(report));
        report[0] = 4;
        DWORD written = 0;
        if (!WriteFile(g_hHID, report, sizeof(report), &written, nullptr) || written == 0) {
            STM32_HID_CloseInternal();
            return false;
        }
    } else {
        if (g_hSTM32 == INVALID_HANDLE_VALUE) return false;
        DWORD errors;
        COMSTAT stat;
        if (!ClearCommError(g_hSTM32, &errors, &stat)) {
            STM32_CloseInternal();
            return false;
        }
    }
    return true;
}

void STM32_PollConnection()
{
    bool needReconnect = false;

    {
        auto lock = STM32Lock();
        needReconnect = !STM32_IsOpenInternal();
    }

    if (!needReconnect) return;

    std::string comPort = STM32_FindComPortByVidPid();
    std::string hidPath;
    if (comPort.empty()) {
        hidPath = FindHIDDevicePath();
    }

    {
        auto lock = STM32Lock();

        STM32_CloseInternal();
        STM32_HID_CloseInternal();

        if (!hidPath.empty()) {
            g_hHID = CreateFileA(hidPath.c_str(),
                GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_EXISTING, 0, nullptr);
            if (g_hHID != INVALID_HANDLE_VALUE) {
                g_useHID = true;
                STM32_SendRawInternal("RST");
                return;
            }
        }

        if (!comPort.empty() && STM32_OpenInternal(comPort.c_str())) {
            g_useHID = false;
            STM32_SendRawInternal("RST");
            return;
        }

        if (STM32_HID_OpenInternal()) {
            STM32_SendRawInternal("RST");
            return;
        }

        for (int i = 1; i <= 32; i++) {
            char portName[16];
            snprintf(portName, sizeof(portName), "COM%d", i);
            if (STM32_OpenInternal(portName)) {
                g_useHID = false;
                return;
            }
        }
    }
}

void STM32_SendRaw(const char* cmd)
{
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return;
    if (!SendCmdInternal(cmd)) {
        CloseOnFailureInternal();
    }
}

bool STM32_SendCmdChecked(const char* cmd)
{
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(cmd);
    if (!ok) {
        CloseOnFailureInternal();
    }
    return ok;
}

bool STM32_EnterBootloader()
{
    auto lock = STM32Lock();
    SendCmdInternal("IAP");
    Sleep(200);
    STM32_CloseInternal();
    STM32_HID_CloseInternal();
    return true;
}

bool STM32_FlashFirmware(const wchar_t* firmwarePath)
{
    std::wstring exeDir = GetExeDir();
    std::wstring dfuPath = exeDir + L"dfu-util.exe";

    HANDLE hDfu = CreateFileW(dfuPath.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hDfu == INVALID_HANDLE_VALUE) {
        return false;
    }
    CloseHandle(hDfu);

    std::wstring cmdLine = L"\"" + dfuPath + L"\" -a 0 -s 0x08000000:leave -D \"" + std::wstring(firmwarePath) + L"\"";

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};

    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    size_t bufLen = cmdLine.size() + 1;
    wchar_t* cmdBuf = (wchar_t*)malloc(bufLen * sizeof(wchar_t));
    if (!cmdBuf) return false;
    wcscpy(cmdBuf, cmdLine.c_str());

    BOOL result = CreateProcessW(nullptr, cmdBuf, nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW, nullptr, exeDir.c_str(), &si, &pi);

    free(cmdBuf);

    if (!result) return false;

    WaitForSingleObject(pi.hProcess, 30000);

    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    return exitCode == 0;
}

bool STM32_KeyboardDown(unsigned int virtualKey)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "KD:%02X", virtualKey);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

bool STM32_KeyboardUp(unsigned int virtualKey)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "KU:%02X", virtualKey);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

bool STM32_KeyboardDownScan(unsigned int scanCode)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "KD,S:%02X", scanCode);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

bool STM32_KeyboardUpScan(unsigned int scanCode)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "KU,S:%02X", scanCode);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

bool STM32_MouseDown(unsigned long flags)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "MD:%02lX", flags);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

bool STM32_MouseUp(unsigned long flags)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "MU:%02lX", flags);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

bool STM32_MouseWheel(int delta)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "MW:%d", delta / 120);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

bool STM32_MouseMove(int x, int y)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "MM:%d,%d", x, y);
    auto lock = STM32Lock();
    if (!STM32_IsOpenInternal()) return false;
    bool ok = SendCmdInternal(buf);
    if (!ok) CloseOnFailureInternal();
    return ok;
}

void STM32_Delay(int ms)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "DELAY:%d", ms);
    {
        auto lock = STM32Lock();
        if (STM32_IsOpenInternal()) {
            if (!SendCmdInternal(buf)) {
                CloseOnFailureInternal();
            }
        }
    }
    Sleep(ms);
}

void STM32_Reset()
{
    STM32_SendRaw("RST");
}
