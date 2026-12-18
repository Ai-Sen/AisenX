// globals_def.cpp — Global variable definitions for Qt build
// These were originally in main.cpp

#include "globals_qt.h"

// Window handle (set by MainWindow after winId() is available)
HWND g_hWnd = nullptr;

// App state
AppConfig g_Config;
std::atomic<bool> g_Done{false};
std::atomic<bool> g_GlobalEnabledAtomic{true};
std::atomic<bool> g_HardwareDetected{false};

int g_SelectedTab = 0;
bool g_ScriptPageNeedsLoad = true;
bool g_LaunchOpen = false;
bool g_ThrowOpen = false;
bool g_MountOpen = false;
bool g_RecallOpen = false;
bool g_AutoCaptureOpen = false;
bool g_AutoClearBoxOpen = false;

// s_AutoCaptureRunning, s_AutoClearBoxRunning
// are defined in script_engine.cpp
std::map<std::string, std::atomic<bool>> g_ScriptShouldRun;
std::map<std::string, std::atomic<bool>> g_ScriptIsRunning;
std::string g_CurrentScriptKey;

POINT g_ImePos = {0, 0};

std::atomic<bool> g_HotkeyCapturing{false};
bool g_IsMaximized = false;
bool g_OverlayVisible = false;
std::atomic<bool> g_IgnoreNextLButtonDown{false};
std::atomic<bool> g_IgnoreNextLButtonUp{false};
std::atomic<bool> g_GlobalToggleKeyDown{false};

// Deferred hook operations
std::atomic<bool> g_PendingConfigSave{false};
std::atomic<DWORD> g_ConfigDirtyTick{0};
std::atomic<int>  g_PendingGlobalToggle{-1};
std::atomic<bool> g_PendingFeatureNotify{false};
std::string g_PendingFeatureNotifyName;
bool g_PendingFeatureNotifyState = false;

// Debug/log
std::string g_DebugNotifyMsg;
float g_DebugNotifyTimer = 0.0f;
std::string g_LastLogMsg;
int g_LastLogCount = 0;
DWORD g_LastLogTick = 0;

// Hotkey capture
std::atomic<Hotkey*> g_CapturingHotkey{nullptr};
std::vector<std::string> g_CapturedModifiers;

// Action editor
bool g_ShowActionEditor = false;
int g_EditingScriptIdx = -1;
bool g_FocusActionEditor = false;

// Toggle notify
float g_GlobalToggleTimer = 0.0f;
bool g_GlobalToggleState = false;
float g_FeatureNotifyTimer = 0.0f;
std::string g_FeatureNotifyMsg;
bool g_FeatureNotifyEnabled = false;

// Firmware update
std::string g_FwUpdateStatus;
float g_FwUpdateTimer = 0.0f;

// Overlay
HWND g_OverlayHwnd = nullptr;
bool g_OverlayActive = false;
POINT g_OverlayCursor = {0, 0};
std::string* g_OverlayTargetX = nullptr;
std::string* g_OverlayTargetY = nullptr;
bool g_OverlayPicked = false;
bool g_OverlayRegionPicked = false;
POINT g_OverlayPickPt = {0, 0};
bool g_OverlayCaptureMode = false;
POINT g_OverlayCapStart = {0, 0};
POINT g_OverlayCapEnd = {0, 0};
std::string g_OverlayCapActionPath;
int* g_OverlayCapResultSX = nullptr;
int* g_OverlayCapResultSY = nullptr;
int* g_OverlayCapResultSW = nullptr;
int* g_OverlayCapResultSH = nullptr;
bool g_OverlayWasActionEditorOpen = false;

HWND g_RecordOverlayHwnd = nullptr;

// Recording
bool g_Recording = false;
DWORD g_RecordStartTime = 0;
std::vector<RecordedEvent> g_RecordedEvents;
int g_RecordingScriptIdx = -1;
int g_RecordFilterFlags = 0x37;  // 默认: bit0=键盘 bit1=左键 bit2=右键 bit3=移动(关) bit4=滚轮 bit5=延时

// Update
std::string g_UpdateStatus;
float g_UpdateProgress = 0.0f;
bool g_UpdateDownloading = false;
bool g_UpdateAvailable = false;
bool g_UpdateReady = false;
std::string g_UpdateNewVersion;
std::string g_UpdateDownloadUrl;
std::string g_UpdateReleaseNotes;

// Incremental update
bool g_UpdateUseManifest = false;
int g_UpdateTotalFiles = 0;
int g_UpdateCompletedFiles = 0;
std::string g_UpdateCurrentFile;
float g_UpdateCurrentFileProgress = 0.0f;
std::vector<std::string> g_UpdateFileList;  // 所有文件列表
std::string g_UpdateManifestUrl;
uint64_t g_UpdateTotalBytes = 0;
uint64_t g_UpdateDownloadedBytes = 0;

// Tray (Win32)
NOTIFYICONDATAW g_NID = {};
HMENU g_TrayMenu = nullptr;
HICON g_IconEnabled = nullptr;
HICON g_IconDisabled = nullptr;

// Dialog
DialogType g_ShowDialog = DIALOG_NONE;
std::string g_DialogMsg;
Hotkey* g_DialogCapTarget = nullptr;
Hotkey g_PendingHotkey;
