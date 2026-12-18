#pragma once

// globals_qt.h — Business logic globals for Qt build
// Excludes ImGui/OpenGL/Win32 UI types

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <map>
#include <atomic>
#include <functional>
#include <cmath>
#include <cfloat>

#include "config.h"
#include "version.h"

struct RecordedEvent {
    enum Type { KeyDown, KeyUp, MouseDown, MouseUp, Wheel, Move };
    Type type;
    DWORD timestamp;
    unsigned int vkCode;
    unsigned long mouseFlags;
    int wheelDelta;
    int x, y;
};

struct InputBoxData {
    const wchar_t* prompt;
    wchar_t* buffer;
    int bufSize;
};

enum DialogType {
    DIALOG_NONE = 0,
    DIALOG_UPGRADE,
    DIALOG_SAVE_SUCCESS,
    DIALOG_SAVE_FAIL,
    DIALOG_HOTKEY_CONFLICT,
    DIALOG_CONFIRM_RESET,
    DIALOG_CONFIRM_UPDATE
};

#define WM_TRAYICON (WM_APP + 1)
#define WM_DO_UPDATE (WM_APP + 2)

// Window handles (needed by hooks.cpp, script_engine.cpp)
extern HWND              g_hWnd;
extern std::atomic<bool> g_Done;

// Business state
extern int               g_SelectedTab;
extern bool              g_ScriptPageNeedsLoad;
extern AppConfig         g_Config;

extern std::atomic<bool> g_GlobalEnabledAtomic;
extern bool              g_LaunchOpen;
extern bool              g_ThrowOpen;
extern bool              g_MountOpen;
extern bool              g_RecallOpen;
extern bool              g_AutoCaptureOpen;
extern bool              g_AutoClearBoxOpen;
extern std::atomic<bool> s_AutoCaptureRunning;
extern std::atomic<bool> s_AutoClearBoxRunning;
extern std::map<std::string, std::atomic<bool>> g_ScriptShouldRun;
extern std::map<std::string, std::atomic<bool>> g_ScriptIsRunning;
extern std::string       g_CurrentScriptKey;
extern POINT             g_ImePos;

extern std::atomic<bool> g_HardwareDetected;
extern std::atomic<bool> g_HotkeyCapturing;
extern std::atomic<bool> g_ScriptSendingInput; // True when script is sending keys via STM32
bool IsScriptSendingInput(); // Check if script sent input recently (within 50ms window)
extern bool              g_IsMaximized;
extern bool              g_OverlayVisible;
extern std::atomic<bool> g_IgnoreNextLButtonDown;
extern std::atomic<bool> g_IgnoreNextLButtonUp;
extern std::atomic<bool> g_GlobalToggleKeyDown;

// Deferred hook operations
extern std::atomic<bool> g_PendingConfigSave;
extern std::atomic<DWORD> g_ConfigDirtyTick;
extern std::atomic<int>  g_PendingGlobalToggle;
extern std::atomic<bool> g_PendingFeatureNotify;
extern std::string       g_PendingFeatureNotifyName;
extern bool              g_PendingFeatureNotifyState;

extern std::string       g_DebugNotifyMsg;
extern float             g_DebugNotifyTimer;
extern std::string       g_LastLogMsg;
extern int               g_LastLogCount;
extern DWORD             g_LastLogTick;
extern std::atomic<Hotkey*> g_CapturingHotkey;
extern std::vector<std::string> g_CapturedModifiers;
extern bool              g_ShowActionEditor;
extern int               g_EditingScriptIdx;
extern bool              g_FocusActionEditor;
extern float             g_GlobalToggleTimer;
extern bool              g_GlobalToggleState;
extern float             g_FeatureNotifyTimer;
extern std::string       g_FeatureNotifyMsg;
extern bool              g_FeatureNotifyEnabled;
extern std::string       g_FwUpdateStatus;
extern float             g_FwUpdateTimer;

// Overlay state (needed by hooks.cpp)
extern HWND              g_OverlayHwnd;
extern bool              g_OverlayActive;
extern POINT             g_OverlayCursor;
extern std::string*      g_OverlayTargetX;
extern std::string*      g_OverlayTargetY;
extern bool              g_OverlayPicked;
extern bool              g_OverlayRegionPicked;
extern POINT             g_OverlayPickPt;
extern bool              g_OverlayCaptureMode;
extern POINT             g_OverlayCapStart;
extern POINT             g_OverlayCapEnd;
extern std::string       g_OverlayCapActionPath;
extern int*              g_OverlayCapResultSX;
extern int*              g_OverlayCapResultSY;
extern int*              g_OverlayCapResultSW;
extern int*              g_OverlayCapResultSH;
extern bool              g_OverlayWasActionEditorOpen;

extern HWND              g_RecordOverlayHwnd;

// Recording
extern bool              g_Recording;
extern DWORD             g_RecordStartTime;
extern std::vector<RecordedEvent> g_RecordedEvents;
extern int               g_RecordingScriptIdx;
extern int               g_RecordFilterFlags;  // 录制筛选位掩码

// Update state
extern std::string       g_UpdateStatus;
extern float             g_UpdateProgress;
extern bool              g_UpdateDownloading;
extern bool              g_UpdateAvailable;
extern bool              g_UpdateReady;
extern std::string       g_UpdateNewVersion;
extern std::string       g_UpdateDownloadUrl;
extern std::string       g_UpdateReleaseNotes;

// Incremental update state
extern bool              g_UpdateUseManifest;
extern int               g_UpdateTotalFiles;
extern int               g_UpdateCompletedFiles;
extern std::string       g_UpdateCurrentFile;
extern float             g_UpdateCurrentFileProgress;
extern std::vector<std::string> g_UpdateFileList;  // 所有文件列表
extern std::string       g_UpdateManifestUrl;
extern uint64_t          g_UpdateTotalBytes;
extern uint64_t          g_UpdateDownloadedBytes;

// Tray (Win32, needed by hooks.cpp)
extern NOTIFYICONDATAW   g_NID;
extern HMENU             g_TrayMenu;
extern HICON             g_IconEnabled;
extern HICON             g_IconDisabled;

// Dialog state
extern DialogType        g_ShowDialog;
extern std::string       g_DialogMsg;
extern Hotkey*           g_DialogCapTarget;
extern Hotkey            g_PendingHotkey;

// Business logic functions
bool IsAppForeground();
std::string GetHotkeyConflictName(const Hotkey& newHk, const Hotkey* excludeHotkey = nullptr);
void StopAllScripts();
void ShowGlobalToggleNotify(bool enabled);
void ShowFeatureNotify(const char* name, bool enabled);
void UpdateIconsForGlobalState(bool enabled);
void MarkConfigDirty();
void CopyToClipboard(const std::string& text);
bool CheckSTM32Hardware();
std::string VirtualKeyToKeyName(unsigned int vk);
void FlushPendingLog();
void WriteLog(const std::string& msg);
void DbgLog(const char* fmt, ...);
void ShowDebugNotify(const std::string& msg, float duration = 5.0f);

void CheckForUpdate();
bool ValidateConfig();
void DownloadUpdate();
void ApplyUpdate();

void HandleScriptTrigger(const ScriptConfig& sc);
void HandleScriptKeyUp(const ScriptConfig& sc);
void ExecuteScriptActions(const std::vector<ScriptAction>& actions, int randRange, const std::string& scriptKey, bool runOnce = false, int loopCount = 0, const std::vector<ScriptVariable>* variables = nullptr, int recordW = 1920, int recordH = 1080, int coordMode = 0, const std::string& coordProcess = "");
std::vector<RecordedEvent> GetRecordedEvents();
std::vector<ScriptAction> ConvertRecordedEvents(const std::vector<RecordedEvent>& events);

void InstallHooks();
void UninstallHooks();

void HandleAutoCapture(const AutoCaptureConfig& cfg);
void StopAutoCapture();
void HandleAutoClearBox(const AutoClearBoxConfig& cfg);
void StopAutoClearBox();

// Overlay functions (called from hooks.cpp)
void HideRecordOverlay();
void HideRunningOverlay();
void ShowRunningOverlay();
bool IsRunningOverlayVisible();
void RestoreMainWindow();

// Overlay control flags (polled by MainWindow bizTimer)
extern std::atomic<bool> g_PendingShowRunningOverlay;
extern std::atomic<bool> g_PendingHideRunningOverlay;
extern std::atomic<bool> g_PendingHideRecordOverlay;
