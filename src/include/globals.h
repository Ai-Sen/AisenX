#pragma once

// When building Qt version, use the Qt-safe header
#ifdef AISENX_QT_BUILD
#include "globals_qt.h"
#else

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <GL/gl.h>
#include <string>
#include <vector>
#include <map>
#include <atomic>
#include <functional>
#include <cmath>
#include <cfloat>

#include "imgui.h"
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

extern HGLRC             g_hRC;
extern HDC               g_hDC;
extern HWND              g_hWnd;
extern std::atomic<bool> g_Done;
extern ImFont*           g_FontNormal;
extern ImFont*           g_FontLarge;
extern ImFont*           g_FontTitle;
extern ImFont*           g_FontSidebar;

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
extern bool              g_IsMaximized;
extern bool              g_OverlayVisible;
extern std::atomic<bool> g_IgnoreNextLButtonDown;
extern std::atomic<bool> g_IgnoreNextLButtonUp;
extern std::atomic<bool> g_GlobalToggleKeyDown;
bool IsScriptSendingInput(); // Check if script sent input recently (within 50ms window)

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

extern bool              g_Recording;
extern DWORD             g_RecordStartTime;
extern std::vector<RecordedEvent> g_RecordedEvents;
extern int               g_RecordingScriptIdx;
extern int               g_RecordFilterFlags;

extern std::string       g_UpdateStatus;
extern float             g_UpdateProgress;
extern bool              g_UpdateDownloading;
extern bool              g_UpdateAvailable;
extern bool              g_UpdateReady;
extern std::string       g_UpdateNewVersion;
extern std::string       g_UpdateDownloadUrl;
extern std::string       g_UpdateReleaseNotes;

extern NOTIFYICONDATAW   g_NID;
extern HMENU             g_TrayMenu;
extern HICON             g_IconEnabled;
extern HICON             g_IconDisabled;
extern GLuint            g_IconTex;

extern DialogType        g_ShowDialog;
extern std::string       g_DialogMsg;
extern Hotkey*           g_DialogCapTarget;
extern Hotkey            g_PendingHotkey;

extern const ImVec4 ACCENT;
extern const ImVec4 ACCENT_LIGHT;
extern const ImVec4 ACCENT_BG;
extern const ImVec4 GREEN;
extern const ImVec4 RED;
extern const ImVec4 ORANGE;
extern const ImVec4 TEXT_DARK;
extern const ImVec4 TEXT_MID;
extern const ImVec4 TEXT_LIGHT;
extern const ImVec4 TEXT_HINT;
extern const ImVec4 BG_WHITE;
extern const ImVec4 BG_OFFWHITE;
extern const ImVec4 BG_CARD;
extern const ImVec4 BORDER_LIGHT;
extern const ImVec4 DIVIDER;
extern const ImVec4 TITLEBAR_BG;

bool IsAppForeground();
std::string GetHotkeyConflictName(const Hotkey& newHk);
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
void RestoreMainWindow();

void CheckForUpdate();
void DownloadUpdate();
void ApplyUpdate();

void HandleScriptTrigger(const ScriptConfig& sc);
void HandleScriptKeyUp(const ScriptConfig& sc);
void ExecuteScriptActions(const std::vector<ScriptAction>& actions, int randRange, const std::string& scriptKey, bool runOnce = false, int loopCount = 0, const std::vector<ScriptVariable>* variables = nullptr, int recordW = 1920, int recordH = 1080, int coordMode = 0, const std::string& coordProcess = "");
std::vector<RecordedEvent> GetRecordedEvents();
std::vector<ScriptAction> ConvertRecordedEvents(const std::vector<RecordedEvent>& events);

void RenderTitleBar();
void RenderSidebar();
void RenderMainContent();
void RenderDialog();
void RenderActionEditorWindow();
ImU32 ColorToU32(ImVec4 c, int a = 255);
void DrawHomeIcon(ImDrawList* dl, ImVec2 c, float s, ImU32 col);
void LoadIconTexture();
void RenderHotkeyCapture(const char* label, Hotkey* hotkey);
const char* GetHotkeyDisplayName(const std::string& name);
bool RenderFeaturePanel(const char* name, bool* open, bool enabled, const char* hotkeyName, const char* desc, bool proOnly, bool* enableToggle, Hotkey* hotkey, bool noPermission = false, std::function<void()> extraWidget = nullptr, std::function<void()> titleWidget = nullptr, bool isRunning = false, bool showStatus = false);
void EndFeaturePanel(bool expanded);
void RenderTextInput(const char* label, std::string* val);
void RenderLoopKeysInput(const char* label, std::vector<std::string>* keys);
void RenderDelaySlider(const char* label, int* val, int maxVal = 1000);
bool ValidateConfig();

void StartOverlayPick(std::string* targetX, std::string* targetY);
void StartRegionCapture(const std::string& actionPath);
void StartRegionPick(int* outSX, int* outSY, int* outSW, int* outSH);
void ShowRecordOverlay();
void HideRecordOverlay();
void ShowRunningOverlay();
void HideRunningOverlay();
bool IsRunningOverlayVisible();
void DrawColorText(HDC hdc, const std::wstring& text, RECT* rc, DWORD flags, COLORREF defaultColor);
INT_PTR CALLBACK InputBoxDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam);

void InstallHooks();
void UninstallHooks();

void RenderHomePage();
void RenderConfigPage();
void RenderScriptPage();
void RenderAdvancedPage();
void RenderSettingsPage();
void RenderAutomationPage();
void HandleAutoCapture(const AutoCaptureConfig& cfg);
void StopAutoCapture();
void HandleAutoClearBox(const AutoClearBoxConfig& cfg);
void StopAutoClearBox();

#endif // AISENX_QT_BUILD
