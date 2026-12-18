#pragma once

// Bridge header for Qt UI to access business logic globals
// WITHOUT including globals.h (which depends on ImGui)

#include "config.h"
#include <string>
#include <atomic>
#include <map>

// Main config
extern AppConfig g_Config;

// Global state
extern std::atomic<bool> g_GlobalEnabledAtomic;
extern std::atomic<bool> g_HardwareDetected;
extern std::atomic<bool> g_Done;

// Feature panel open states
extern bool g_LaunchOpen;
extern bool g_ThrowOpen;
extern bool g_MountOpen;
extern bool g_RecallOpen;
extern bool g_AutoCaptureOpen;
extern bool g_AutoClearBoxOpen;

// Script state
extern std::map<std::string, std::atomic<bool>> g_ScriptShouldRun;
extern std::map<std::string, std::atomic<bool>> g_ScriptIsRunning;
extern std::string g_CurrentScriptKey;

// Script page
extern bool g_ScriptPageNeedsLoad;

// Action editor
extern bool g_ShowActionEditor;
extern int g_EditingScriptIdx;
extern bool g_FocusActionEditor;

// Auto features running state
extern std::atomic<bool> s_AutoCaptureRunning;
extern std::atomic<bool> s_AutoClearBoxRunning;

// Update state
extern bool g_UpdateAvailable;
extern std::string g_UpdateNewVersion;
extern std::string g_UpdateDownloadUrl;
extern std::string g_UpdateReleaseNotes;
extern std::string g_UpdateStatus;
extern float g_UpdateProgress;
extern bool g_UpdateDownloading;

// Notification state
extern float g_GlobalToggleTimer;
extern bool g_GlobalToggleState;
extern float g_FeatureNotifyTimer;
extern std::string g_FeatureNotifyMsg;
extern bool g_FeatureNotifyEnabled;

// Recording
extern bool g_Recording;

// Config functions (implemented in config.cpp, has Win32 deps but no ImGui)
void LoadConfig(AppConfig& cfg);
void SaveConfig(const AppConfig& cfg);
void LoadScripts(AppConfig& cfg);
void WriteScriptFullJson(const std::string& filename, const std::string& name,
    const std::string& hotkey, int triggerMode, int randRange, bool active,
    int loopCount, const std::vector<ScriptAction>& actions,
    const std::string& group = "", const std::vector<ScriptVariable>& variables = {},
    const ScriptTrigger& trigger = ScriptTrigger(),
    int recordW = 1920, int recordH = 1080, int coordMode = 0,
    const std::string& coordProcess = "");

// Functions from main.cpp / features.cpp
void StopAllScripts();
void MarkConfigDirty();
void UpdateIconsForGlobalState();
