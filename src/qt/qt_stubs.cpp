// qt_stubs.cpp — Real implementations for Qt build
// Replaces ImGui-era functions with Qt-compatible versions

#include "globals_qt.h"
#include "HookBridge.h"
#include <cstdio>
#include <cstdarg>
#include <string>
#include <windows.h>
#include <setupapi.h>

// ============================================================
// Logging
// ============================================================

static std::string s_LastLogMsg;
static int         s_LastLogCount = 0;
static DWORD       s_LastLogTick  = 0;

void WriteLog(const std::string& msg) {
    if (!g_Config.debugMode) return;

    DWORD nowTick = GetTickCount();
    if (msg == s_LastLogMsg && (nowTick - s_LastLogTick) < 5000) {
        s_LastLogCount++;
        s_LastLogTick = nowTick;
        return;
    }

    FlushPendingLog();

    SYSTEMTIME st;
    GetLocalTime(&st);
    char timeStr[32];
    snprintf(timeStr, sizeof(timeStr), "[%04d-%02d-%02d %02d:%02d:%02d.%03d]",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    s_LastLogMsg = std::string(timeStr) + " " + msg;
    s_LastLogCount = 1;
    s_LastLogTick = nowTick;
}

void FlushPendingLog() {
    if (s_LastLogCount > 0 && !s_LastLogMsg.empty()) {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring logPath(exePath);
        size_t pos = logPath.find_last_of(L"\\/");
        if (pos != std::wstring::npos) logPath = logPath.substr(0, pos + 1);
        logPath += L"debug.log";

        // 检查文件是否存在，不存在则创建并写入 UTF-8 BOM
        DWORD fileAttr = GetFileAttributesW(logPath.c_str());
        bool isNewFile = (fileAttr == INVALID_FILE_ATTRIBUTES);

        FILE* fp = _wfopen(logPath.c_str(), L"ab");
        if (fp) {
            if (isNewFile) {
                unsigned char bom[] = {0xEF, 0xBB, 0xBF};
                fwrite(bom, 1, 3, fp);
            }
            if (s_LastLogCount > 1) {
                fprintf(fp, "%s (x%d)\r\n", s_LastLogMsg.c_str(), s_LastLogCount);
            } else {
                fprintf(fp, "%s\r\n", s_LastLogMsg.c_str());
            }
            fclose(fp);
        }
        s_LastLogCount = 0;
        s_LastLogMsg.clear();
    }
}

void DbgLog(const char* fmt, ...) {
    if (!g_Config.debugMode) return;
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    WriteLog(std::string(buf));
}

void ShowDebugNotify(const std::string& msg, float duration) {
    g_DebugNotifyMsg = msg;
    g_DebugNotifyTimer = duration;
    WriteLog(msg);
}

// ============================================================
// Notifications — set global state, MainWindow bizTimer picks up
// ============================================================

void ShowGlobalToggleNotify(bool enabled) {
    g_GlobalToggleState = enabled;
    g_GlobalToggleTimer = 2.0f;
    // Also notify via HookBridge for tray balloon
    HookBridge::instance()->globalToggleChanged(enabled);
}

void ShowFeatureNotify(const char* name, bool enabled) {
    if (g_Config.notifyMode == 0) return; // 不通知
    if (g_Config.notifyMode == 1) return; // 悬浮窗模式，由运行悬浮窗自动处理
    // notifyMode == 2: 气泡通知
    g_FeatureNotifyMsg = std::string(name) + (enabled ? " 已开启" : " 已关闭");
    g_FeatureNotifyEnabled = enabled;
    g_FeatureNotifyTimer = 2.0f;
    HookBridge::instance()->featureToggled(QString::fromUtf8(name), enabled);
}

void UpdateIconsForGlobalState(bool enabled) {
    (void)enabled;
    // TrayIcon is updated via bizTimer polling g_Config.globalEnabled
}

// ============================================================
// Config
// ============================================================

void MarkConfigDirty() {
    g_PendingConfigSave.store(true);
    g_ConfigDirtyTick.store(GetTickCount());
}

// ============================================================
// Clipboard
// ============================================================

void CopyToClipboard(const std::string& text) {
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (hMem) {
        char* p = (char*)GlobalLock(hMem);
        memcpy(p, text.c_str(), text.size() + 1);
        GlobalUnlock(hMem);
        SetClipboardData(CF_TEXT, hMem);
    }
    CloseClipboard();
}

// ============================================================
// Hardware check
// ============================================================

bool CheckSTM32Hardware() {
    HDEVINFO hDevInfo = SetupDiGetClassDevsA(nullptr, "USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES);
    if (hDevInfo == INVALID_HANDLE_VALUE) return false;

    SP_DEVINFO_DATA devInfo = { sizeof(SP_DEVINFO_DATA) };
    char busReport[256];

    for (DWORD i = 0; SetupDiEnumDeviceInfo(hDevInfo, i, &devInfo); i++) {
        if (SetupDiGetDeviceRegistryPropertyA(hDevInfo, &devInfo, SPDRP_HARDWAREID,
            nullptr, (PBYTE)busReport, sizeof(busReport), nullptr)) {
            for (char* p = busReport; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
            if (strstr(busReport, "VID_0483") && strstr(busReport, "PID_5740")) {
                SetupDiDestroyDeviceInfoList(hDevInfo);
                return true;
            }
            if (strstr(busReport, "VID_1EAF") && strstr(busReport, "PID_0003")) {
                SetupDiDestroyDeviceInfoList(hDevInfo);
                return true;
            }
        }
        if (SetupDiGetDeviceRegistryPropertyA(hDevInfo, &devInfo, SPDRP_DEVICEDESC,
            nullptr, (PBYTE)busReport, sizeof(busReport), nullptr)) {
            if (strstr(busReport, "STM32") || strstr(busReport, "stm32")) {
                SetupDiDestroyDeviceInfoList(hDevInfo);
                return true;
            }
        }
    }

    SetupDiDestroyDeviceInfoList(hDevInfo);
    return false;
}

// ============================================================
// Key name conversion
// ============================================================

std::string VirtualKeyToKeyName(unsigned int vk) {
    if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)vk);
    if (vk >= '0' && vk <= '9') return std::string(1, (char)vk);
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num" + std::string(1, (char)('0' + vk - VK_NUMPAD0));
    switch (vk) {
        case VK_ESCAPE: return "Esc";
        case VK_TAB: return "Tab";
        case VK_CAPITAL: return "CapsLock";
        case VK_SPACE: return "Space";
        case VK_RETURN: return "Enter";
        case VK_BACK: return "Backspace";
        case VK_DELETE: return "Delete";
        case VK_INSERT: return "Insert";
        case VK_HOME: return "Home";
        case VK_END: return "End";
        case VK_PRIOR: return "PgUp";
        case VK_NEXT: return "PgDn";
        case VK_UP: return "Up";
        case VK_DOWN: return "Down";
        case VK_LEFT: return "Left";
        case VK_RIGHT: return "Right";
        case VK_SHIFT: return "Shift";
        case VK_CONTROL: return "Ctrl";
        case VK_MENU: return "Alt";
        case VK_LCONTROL: return "LCtrl";
        case VK_RCONTROL: return "RCtrl";
        case VK_LSHIFT: return "LShift";
        case VK_RSHIFT: return "RShift";
        case VK_LMENU: return "LAlt";
        case VK_RMENU: return "RAlt";
        case VK_LWIN: return "LWin";
        case VK_RWIN: return "RWin";
        case VK_APPS: return "Apps";
        case VK_SNAPSHOT: return "PrintScreen";
        case VK_SCROLL: return "ScrollLock";
        case VK_PAUSE: return "Pause";
        case VK_NUMLOCK: return "NumLock";
        case VK_MULTIPLY: return "Num*";
        case VK_ADD: return "Num+";
        case VK_SUBTRACT: return "Num-";
        case VK_DECIMAL: return "Num.";
        case VK_DIVIDE: return "Num/";
        default: return "Key" + std::to_string(vk);
    }
}

// ============================================================
// App state
// ============================================================

bool IsAppForeground() {
    HWND fg = GetForegroundWindow();
    if (fg == g_hWnd) return true;
    DWORD fgPid = 0;
    GetWindowThreadProcessId(fg, &fgPid);
    return fgPid == GetCurrentProcessId();
}

std::string GetHotkeyConflictName(const Hotkey& newHk, const Hotkey* excludeHotkey) {
    if (newHk.type == Hotkey::None || newHk.name.empty()) return "";
    auto check = [&](const Hotkey& hk, const char* name) -> std::string {
        if (&hk == excludeHotkey) return "";
        if (hk.type == Hotkey::None || hk.name.empty()) return "";
        if (hk.type == newHk.type && hk.name == newHk.name) return name;
        return "";
    };
    std::string r;
    r = check(g_Config.globalToggleHotkey, "开关热键"); if (!r.empty()) return r;
    r = check(g_Config.launch.hotkey, "跑图"); if (!r.empty()) return r;
    r = check(g_Config.throwCfg.hotkey, "快捷投掷咕噜球"); if (!r.empty()) return r;
    r = check(g_Config.mount.hotkey, "快速卡同乘切爱分享"); if (!r.empty()) return r;
    r = check(g_Config.mount2.hotkey, "快速卡同乘切爱分享（2）"); if (!r.empty()) return r;
    r = check(g_Config.recall.hotkey, "快速召回出战精灵"); if (!r.empty()) return r;
    r = check(g_Config.autoCapture.hotkey, "自动捕捉"); if (!r.empty()) return r;
    r = check(g_Config.autoClearBox.hotkey, "自动清童话绿球"); if (!r.empty()) return r;
    for (const auto& sc : g_Config.scripts) {
        r = check(sc.hotkey, sc.displayName.empty() ? sc.filename.c_str() : sc.displayName.c_str());
        if (!r.empty()) return r;
    }
    return "";
}

void StopAllScripts() {
    // 停止所有脚本
    for (auto& [key, shouldRun] : g_ScriptShouldRun) {
        shouldRun.store(false);
    }
    // 停止自动化功能
    StopAutoCapture();
    StopAutoClearBox();
}

// ============================================================
// Overlay stubs — controlled via global flags, MainWindow polls
// ============================================================

// Global flags for overlay control (polled by MainWindow bizTimer)
std::atomic<bool> g_PendingShowRunningOverlay{false};
std::atomic<bool> g_PendingHideRunningOverlay{false};
std::atomic<bool> g_PendingHideRecordOverlay{false};

void ShowRunningOverlay() {
    g_PendingShowRunningOverlay.store(true);
}

void HideRunningOverlay() {
    g_PendingHideRunningOverlay.store(true);
}

bool IsRunningOverlayVisible() {
    return g_OverlayVisible;
}

void HideRecordOverlay() {
    g_PendingHideRecordOverlay.store(true);
}

void RestoreMainWindow() {
    if (g_hWnd) {
        ShowWindow(g_hWnd, SW_RESTORE);
        SetForegroundWindow(g_hWnd);
    }
}

// The actual g_hWnd is defined in globals_def.cpp for Qt build
// (already declared extern in globals_qt.h)
