#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <functional>
#include <shlwapi.h>
#include <map>
#include <set>

#include "config.h"
#include "input_sim.h"

static std::wstring g_configPathW;

static std::wstring GetConfigPathW() {
    if (!g_configPathW.empty()) return g_configPathW;
    wchar_t wbuf[MAX_PATH];
    GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
    std::wstring exePath(wbuf);
    size_t pos = exePath.find_last_of(L"\\/");
    g_configPathW = exePath.substr(0, pos) + L"\\config.ini";
    return g_configPathW;
}

// 返回UTF-8路径，供Qt等UTF-8环境使用
std::string GetConfigPath() {
    const std::wstring& wp = GetConfigPathW();
    int len = WideCharToMultiByte(CP_UTF8, 0, wp.c_str(), (int)wp.size(), nullptr, 0, nullptr, nullptr);
    std::string out(len, 0);
    WideCharToMultiByte(CP_UTF8, 0, wp.c_str(), (int)wp.size(), &out[0], len, nullptr, nullptr);
    return out;
}

std::string GetScriptsPath() {
    wchar_t wbuf[MAX_PATH];
    GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
    int len = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return ".\\scripts\\";
    std::string exePath(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, &exePath[0], len, nullptr, nullptr);
    size_t pos = exePath.find_last_of("\\/");
    return exePath.substr(0, pos) + "\\scripts\\";
}

std::vector<std::string> SplitString(const std::string& s, char delim) {
    std::vector<std::string> tokens;
    std::istringstream iss(s);
    std::string token;
    while (std::getline(iss, token, delim)) {
        // 去除回车符
        if (!token.empty() && token.back() == '\r') {
            token.pop_back();
        }
        // 只去除首尾空格，保留中间空格
        size_t start = token.find_first_not_of(" \t");
        size_t end = token.find_last_not_of(" \t");
        if (start != std::string::npos && end != std::string::npos) {
            tokens.push_back(token.substr(start, end - start + 1));
        }
    }
    return tokens;
}

static FILE* g_debugLog = nullptr;

void DebugLog(const std::string& msg) {
    if (!g_debugLog) {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring logPath(exePath);
        size_t pos = logPath.find_last_of(L"\\/");
        if (pos != std::wstring::npos) logPath = logPath.substr(0, pos + 1);
        else logPath.clear();
        logPath += L"debug.log";
        g_debugLog = _wfopen(logPath.c_str(), L"a");
    }
    if (g_debugLog) {
        fprintf(g_debugLog, "%s\n", msg.c_str());
        fflush(g_debugLog);
    }
    OutputDebugStringA((msg + "\n").c_str());
}

static std::string GetIniString(const char* section, const char* key, const char* defaultVal) {
    std::string configPath = GetConfigPath();

    // 确保文件存在
    {
        std::ifstream check(configPath);
        if (!check.is_open()) {
            std::ofstream create(configPath, std::ios::binary);
            if (create.is_open()) create.close();
        }
    }

    std::ifstream file(configPath, std::ios::binary);
    if (!file.is_open()) return defaultVal;

    std::string line;
    std::string currentSection;
    bool inTargetSection = false;

    while (std::getline(file, line)) {
        // 去除行尾的 \r 和 \n
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
            line.pop_back();
        }

        // 跳过空行
        if (line.empty()) continue;

        // 检查是否是 section
        if (line.front() == '[' && line.back() == ']') {
            currentSection = line.substr(1, line.size() - 2);
            inTargetSection = (currentSection == section);
            continue;
        }

        // 如果在目标 section 中，查找 key
        if (inTargetSection) {
            size_t eqPos = line.find('=');
            if (eqPos != std::string::npos) {
                std::string lineKey = line.substr(0, eqPos);
                if (lineKey == key) {
                    return line.substr(eqPos + 1);
                }
            }
        }
    }

    return defaultVal;
}

static int GetIniInt(const char* section, const char* key, int defaultVal) {
    std::string val = GetIniString(section, key, "");
    if (val.empty()) return defaultVal;
    try {
        return std::stoi(val);
    } catch (...) {
        return defaultVal;
    }
}

static void SetIniString(const char* section, const char* key, const std::string& value) {
    std::string configPath = GetConfigPath();

    std::vector<std::string> lines;
    bool found = false;
    bool inTargetSection = false;

    // 读取现有内容
    {
        std::ifstream inFile(configPath, std::ios::binary);
        if (inFile.is_open()) {
            std::string line;
            while (std::getline(inFile, line)) {
                // 去除行尾的 \r
                if (!line.empty() && line.back() == '\r') line.pop_back();

                // 检查是否是 section
                if (!line.empty() && line.front() == '[' && line.back() == ']') {
                    std::string sec = line.substr(1, line.size() - 2);
                    if (inTargetSection && !found) {
                        // 在离开目标 section 前添加新 key
                        lines.push_back(std::string(key) + "=" + value);
                        found = true;
                    }
                    inTargetSection = (sec == section);
                }

                // 如果在目标 section 中，查找并替换 key
                if (inTargetSection && !found) {
                    size_t eqPos = line.find('=');
                    if (eqPos != std::string::npos) {
                        std::string lineKey = line.substr(0, eqPos);
                        if (lineKey == key) {
                            line = std::string(key) + "=" + value;
                            found = true;
                        }
                    }
                }

                lines.push_back(line);
            }
            inFile.close();

            // 如果在文件末尾还在目标 section 中
            if (inTargetSection && !found) {
                lines.push_back(std::string(key) + "=" + value);
                found = true;
            }
        }
    }

    // 如果 section 不存在，添加新 section
    if (!found) {
        if (!lines.empty() && !lines.back().empty()) {
            lines.push_back("");  // 空行分隔
        }
        lines.push_back(std::string("[") + section + "]");
        lines.push_back(std::string(key) + "=" + value);
    }

    // 写入文件
    std::ofstream outFile(configPath, std::ios::binary);
    if (outFile.is_open()) {
        for (size_t i = 0; i < lines.size(); i++) {
            outFile << lines[i] << "\r\n";
        }
        outFile.close();
    }
}

static void SetIniInt(const char* section, const char* key, int value) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", value);
    SetIniString(section, key, buf);
}

void LoadConfig(AppConfig& cfg) {
    cfg.globalEnabled = GetIniInt("General", "GlobalEnabled", 1) != 0;
    cfg.globalToggleHotkey = ParseHotkey(GetIniString("General", "GlobalToggleHotkey", "F7"));
    cfg.overlayLockHotkey = ParseHotkey(GetIniString("General", "OverlayLockHotkey", "F11"));
    if (cfg.overlayLockHotkey.name.empty() || cfg.overlayLockHotkey.scanCode == 0) {
        cfg.overlayLockHotkey = ParseHotkey("F11");
    }
    cfg.disableSTM32 = GetIniInt("General", "DisableSTM32", 0) != 0;
    cfg.autoStart = GetIniInt("General", "AutoStart", 1) != 0;
    cfg.openDocOnStart = GetIniInt("General", "OpenDocOnStart", 0) != 0;
    cfg.notifyMode = GetIniInt("General", "NotifyMode", 1);
    cfg.notifyDuration = GetIniInt("General", "NotifyDuration", 1500);
    cfg.notifyX = GetIniInt("General", "NotifyX", -1);
    cfg.notifyY = GetIniInt("General", "NotifyY", -1);
    cfg.autoCheckUpdate = GetIniInt("General", "AutoCheckUpdate", 0) != 0;
    cfg.runningOverlayX = GetIniInt("General", "RunningOverlayX", 1600);
    cfg.runningOverlayY = GetIniInt("General", "RunningOverlayY", 100);
    cfg.runningOverlayWidth = GetIniInt("General", "RunningOverlayWidth", 280);
    cfg.overlayFontSize = GetIniInt("General", "OverlayFontSize", 18);

    cfg.launch.enabled = GetIniInt("Launch", "Enabled", 1) != 0;
    cfg.launch.hotkey = ParseHotkey(GetIniString("Launch", "Hotkey", "XButton2"));
    cfg.launch.click = GetIniInt("Launch", "Click", 1);
    cfg.launch.loopKeys = SplitString(GetIniString("Launch", "LoopKeys", "1,3,5,2,4,6"), ',');
    cfg.launch.delay1 = GetIniInt("Launch", "Delay1", 200);
    cfg.launch.delay2 = GetIniInt("Launch", "Delay2", 80);
    cfg.launch.releaseDelay = GetIniInt("Launch", "ReleaseDelay", 80);
    cfg.launch.randRange = GetIniInt("Launch", "RandRange", 30);
    cfg.launch.pressEBeforeDelay = GetIniInt("Launch", "PressEBeforeDelay", 60);
    cfg.launch.pressEHoldMs = GetIniInt("Launch", "PressEHoldMs", 60);
    cfg.launch.pressEAfterDelay = GetIniInt("Launch", "PressEAfterDelay", 60);
    cfg.launch.pressE = GetIniInt("Launch", "PressE", 0) != 0;

    cfg.throwCfg.enabled = GetIniInt("Throw", "Enabled", 1) != 0;
    cfg.throwCfg.hotkey = ParseHotkey(GetIniString("Throw", "Hotkey", "XButton1"));
    cfg.throwCfg.delay1 = GetIniInt("Throw", "Delay1", 40);
    cfg.throwCfg.delay2 = GetIniInt("Throw", "Delay2", 40);
    cfg.throwCfg.delay3 = GetIniInt("Throw", "Delay3", 40);
    cfg.throwCfg.delay4 = GetIniInt("Throw", "Delay4", 40);
    cfg.throwCfg.randRange = GetIniInt("Throw", "RandRange", 15);
    cfg.throwCfg.delayBeforeClick = GetIniInt("Throw", "DelayBeforeClick", 25);

    cfg.mount.enabled = GetIniInt("Mount", "Enabled", 1) != 0;
    cfg.mount.hotkey = ParseHotkey(GetIniString("Mount", "Hotkey", "Up"));
    cfg.mount.order = GetIniInt("Mount", "Order", 1);
    cfg.mount.slotKey = GetIniString("Mount", "SlotKey", "1");
    cfg.mount.delay1 = GetIniInt("Mount", "Delay1", 150);
    cfg.mount.delay2 = GetIniInt("Mount", "Delay2", 150);
    cfg.mount.delay3 = GetIniInt("Mount", "Delay3", 150);
    cfg.mount.ctrlBeforeDelay = GetIniInt("Mount", "CtrlBeforeDelay", 100);
    cfg.mount.wheelAfterDelay = GetIniInt("Mount", "WheelAfterDelay", 100);
    cfg.mount.ctrlAfterDelay = GetIniInt("Mount", "CtrlAfterDelay", 100);
    cfg.mount.slotKeyHoldMs = GetIniInt("Mount", "SlotKeyHoldMs", 50);
    cfg.mount.rKeyHoldMs = GetIniInt("Mount", "RKeyHoldMs", 50);
    cfg.mount.endDelay = GetIniInt("Mount", "EndDelay", 100);
    cfg.mount.randRange = GetIniInt("Mount", "RandRange", 50);

    cfg.mount2.enabled = GetIniInt("Mount2", "Enabled", 0) != 0;
    cfg.mount2.hotkey = ParseHotkey(GetIniString("Mount2", "Hotkey", "Down"));
    cfg.mount2.order = GetIniInt("Mount2", "Order", 2);
    cfg.mount2.slotKey = GetIniString("Mount2", "SlotKey", "1");
    cfg.mount2.delay1 = GetIniInt("Mount2", "Delay1", 150);
    cfg.mount2.delay2 = GetIniInt("Mount2", "Delay2", 150);
    cfg.mount2.delay3 = GetIniInt("Mount2", "Delay3", 150);
    cfg.mount2.ctrlBeforeDelay = GetIniInt("Mount2", "CtrlBeforeDelay", 100);
    cfg.mount2.wheelAfterDelay = GetIniInt("Mount2", "WheelAfterDelay", 100);
    cfg.mount2.ctrlAfterDelay = GetIniInt("Mount2", "CtrlAfterDelay", 100);
    cfg.mount2.slotKeyHoldMs = GetIniInt("Mount2", "SlotKeyHoldMs", 50);
    cfg.mount2.rKeyHoldMs = GetIniInt("Mount2", "RKeyHoldMs", 50);
    cfg.mount2.endDelay = GetIniInt("Mount2", "EndDelay", 100);
    cfg.mount2.randRange = GetIniInt("Mount2", "RandRange", 50);

    cfg.recall.enabled = GetIniInt("Recall", "Enabled", 1) != 0;
    cfg.recall.hotkey = ParseHotkey(GetIniString("Recall", "Hotkey", "MButton"));
    cfg.recall.mode = GetIniInt("Recall", "Mode", 1);
    cfg.recall.key = GetIniString("Recall", "Key", "k");
    cfg.recall.endKey = GetIniString("Recall", "EndKey", "Esc");
    cfg.recall.loopKeys = SplitString(GetIniString("Recall", "LoopKeys", "1,2,3,4,5,6"), ',');
    cfg.recall.delay1 = GetIniInt("Recall", "Delay1", 0);
    cfg.recall.delay2 = GetIniInt("Recall", "Delay2", 50);
    cfg.recall.delay3 = GetIniInt("Recall", "Delay3", 500);
    cfg.recall.delay4 = GetIniInt("Recall", "Delay4", 50);
    cfg.recall.delay5 = GetIniInt("Recall", "Delay5", 50);
    cfg.recall.delay6 = GetIniInt("Recall", "Delay6", 50);
    cfg.recall.delay7 = GetIniInt("Recall", "Delay7", 300);
    cfg.recall.delay8 = GetIniInt("Recall", "Delay8", 300);
    cfg.recall.randRange = GetIniInt("Recall", "RandRange", 10);

    cfg.autoCapture.enabled = GetIniInt("AutoCapture", "Enabled", 0) != 0;
    cfg.autoCapture.hotkey = ParseHotkey(GetIniString("AutoCapture", "Hotkey", ""));
    cfg.autoCapture.resolution = GetIniInt("AutoCapture", "Resolution", 0);
    cfg.autoCapture.spiritModel = GetIniString("AutoCapture", "SpiritModel", "Wolf.aism");
    cfg.autoCapture.fightConfThreshold = GetIniInt("AutoCapture", "FightConf", 56) / 100.0f;
    cfg.autoCapture.fightNmsThreshold = GetIniInt("AutoCapture", "FightNms", 30) / 100.0f;
    cfg.autoCapture.spiritConfThreshold = GetIniInt("AutoCapture", "SpiritConf", 50) / 100.0f;
    cfg.autoCapture.spiritNmsThreshold = GetIniInt("AutoCapture", "SpiritNms", 52) / 100.0f;
    cfg.autoCapture.searchConfThreshold = GetIniInt("AutoCapture", "SearchConf", 53) / 100.0f;
    cfg.autoCapture.searchNmsThreshold = GetIniInt("AutoCapture", "SearchNms", 51) / 100.0f;
    cfg.autoCapture.alignThresholdX = GetIniInt("AutoCapture", "AlignX", 24);
    cfg.autoCapture.alignThresholdY = GetIniInt("AutoCapture", "AlignY", 30);
    cfg.autoCapture.nearHeightThreshold = GetIniInt("AutoCapture", "NearH", 54);
    cfg.autoCapture.maxAlignIter = GetIniInt("AutoCapture", "MaxAlign", 8);
    cfg.autoCapture.maxApproachIter = GetIniInt("AutoCapture", "MaxApproach", 5);
    cfg.autoCapture.maxSearchIter = GetIniInt("AutoCapture", "MaxSearch", 4);
    cfg.autoCapture.walkDuration = GetIniInt("AutoCapture", "WalkDur", 1000);
    cfg.autoCapture.moveDuration = GetIniInt("AutoCapture", "MoveDur", 20);
    cfg.autoCapture.searchOffset = GetIniInt("AutoCapture", "SearchOff", 150);
    cfg.autoCapture.fightClick1X = GetIniInt("AutoCapture", "FC1X", 918);
    cfg.autoCapture.fightClick1Y = GetIniInt("AutoCapture", "FC1Y", 540);
    cfg.autoCapture.fightClick2X = GetIniInt("AutoCapture", "FC2X", 1104);
    cfg.autoCapture.fightClick2Y = GetIniInt("AutoCapture", "FC2Y", 900);
    cfg.autoCapture.blockX1 = GetIniInt("AutoCapture", "BX1", 700);
    cfg.autoCapture.blockY1 = GetIniInt("AutoCapture", "BY1", 710);
    cfg.autoCapture.blockX2 = GetIniInt("AutoCapture", "BX2", 900);
    cfg.autoCapture.blockY2 = GetIniInt("AutoCapture", "BY2", 890);

    cfg.autoClearBox.enabled = GetIniInt("AutoClearBox", "Enabled", 0) != 0;
    cfg.autoClearBox.hotkey = ParseHotkey(GetIniString("AutoClearBox", "Hotkey", ""));
    cfg.autoClearBox.resolution = GetIniInt("AutoClearBox", "Resolution", 0);
    cfg.autoClearBox.clickX1 = GetIniInt("AutoClearBox", "CX1", 918);
    cfg.autoClearBox.clickY1 = GetIniInt("AutoClearBox", "CY1", 540);
    cfg.autoClearBox.clickX2 = GetIniInt("AutoClearBox", "CX2", 1104);
    cfg.autoClearBox.clickY2 = GetIniInt("AutoClearBox", "CY2", 900);
    cfg.autoClearBox.alignThreshold = GetIniInt("AutoClearBox", "Align", 30);
    cfg.autoClearBox.moveDuration = GetIniInt("AutoClearBox", "MoveDur", 20);
    cfg.autoClearBox.cruiseOffset = GetIniInt("AutoClearBox", "CruiseOff", 150);
    cfg.autoClearBox.walkDuration = GetIniInt("AutoClearBox", "WalkDur", 3000);
    cfg.autoClearBox.skillSlot = GetIniInt("AutoClearBox", "SkillSlot", 3);
    cfg.autoClearBox.spiritSlot = GetIniInt("AutoClearBox", "SpiritSlot", 1);
    cfg.autoClearBox.juNeng = GetIniInt("AutoClearBox", "JuNeng", 0) != 0;
    cfg.autoClearBox.skillWaitMs = GetIniInt("AutoClearBox", "SkillWaitMs", 12000);
    cfg.autoClearBox.captureWaitMs = GetIniInt("AutoClearBox", "CaptureWaitMs", 15000);
    cfg.autoClearBox.alignRecoverIter = GetIniInt("AutoClearBox", "AlignRecover", 5);
    cfg.autoClearBox.alignRecoverStepMul = GetIniInt("AutoClearBox", "AlignRecoverMul", 1);
    cfg.autoClearBox.rotateAngle = GetIniInt("AutoClearBox", "RotateAngle", 0);
    cfg.autoClearBox.useGpu = GetIniInt("AutoClearBox", "UseGpu", 1) != 0;
    cfg.autoClearBox.nearHeightThreshold = GetIniInt("AutoClearBox", "NearH", 54);
    cfg.autoClearBox.maxApproachIter = GetIniInt("AutoClearBox", "MaxApproach", 5);

    cfg.autoRunMap.enabled = GetIniInt("AutoRunMap", "Enabled", 0) != 0;
    cfg.autoRunMap.hotkey = ParseHotkey(GetIniString("AutoRunMap", "Hotkey", ""));
    cfg.autoRunMap.logicMapPath = GetIniString("AutoRunMap", "LogicMapPath", "navigate\\rocom_poi_overlay.png");
    cfg.autoRunMap.displayMapPath = GetIniString("AutoRunMap", "DisplayMapPath", "navigate\\rocom_caiji_overlay.png");
    cfg.autoRunMap.routeJsonPath = GetIniString("AutoRunMap", "RouteJsonPath", "navigate\\rocom_caiji_points.json");
    cfg.autoRunMap.anchorsPath = GetIniString("AutoRunMap", "AnchorsPath", "navigate\\sift_anchors.bin");
    cfg.autoRunMap.minimapX = GetIniInt("AutoRunMap", "MinimapX", 1853);
    cfg.autoRunMap.minimapY = GetIniInt("AutoRunMap", "MinimapY", 292);
    cfg.autoRunMap.minimapW = GetIniInt("AutoRunMap", "MinimapW", 150);
    cfg.autoRunMap.minimapH = GetIniInt("AutoRunMap", "MinimapH", 150);
    cfg.autoRunMap.siftNFeatures = GetIniInt("AutoRunMap", "SiftNFeatures", 360);
    cfg.autoRunMap.mapNFeatures = GetIniInt("AutoRunMap", "MapNFeatures", 120000);
    cfg.autoRunMap.matchRatio = GetIniInt("AutoRunMap", "MatchRatio", 86) / 100.0f;
    cfg.autoRunMap.minMatchCount = GetIniInt("AutoRunMap", "MinMatchCount", 6);
    cfg.autoRunMap.ransacThreshold = GetIniInt("AutoRunMap", "RansacThreshold", 80) / 10.0f;
    cfg.autoRunMap.localSearchRadius = GetIniInt("AutoRunMap", "LocalSearchRadius", 400);
    cfg.autoRunMap.forceRelocAfterLost = GetIniInt("AutoRunMap", "ForceRelocAfterLost", 10);
    cfg.autoRunMap.waypointReachRadius = GetIniInt("AutoRunMap", "WaypointReachRadius", 30);
    cfg.autoRunMap.moveIntervalMs = GetIniInt("AutoRunMap", "MoveIntervalMs", 50);
    cfg.autoRunMap.enableMouseRotation = GetIniInt("AutoRunMap", "EnableMouseRotation", 0) != 0;
    cfg.autoRunMap.mouseRotationSensitivity = GetIniInt("AutoRunMap", "MouseRotSensitivity", 5);
    cfg.autoRunMap.selectedMarkType = GetIniInt("AutoRunMap", "SelectedMarkType", 0);
    cfg.autoRunMap.loopRoute = GetIniInt("AutoRunMap", "LoopRoute", 1) != 0;

    cfg.groupOrder = SplitString(GetIniString("Scripts", "GroupOrder", "预设"), ',');
    cfg.scriptOrder = SplitString(GetIniString("Scripts", "ScriptOrder", "一键放生一页精灵1k.json,普通速度丢球.json,快速丢球（骑乘）.json"), ',');
    cfg.collapsedGroups = SplitString(GetIniString("Scripts", "CollapsedGroups", ""), ',');
    cfg.recordOverlayX = GetIniInt("General", "RecordOverlayX", -1);
    cfg.recordOverlayY = GetIniInt("General", "RecordOverlayY", -1);

    LoadScripts(cfg);
}

void SaveConfig(const AppConfig& cfg) {
    OutputDebugStringA("SaveConfig: saving configuration...\n");

    SetIniInt("General", "Version", 1);
    SetIniInt("General", "GlobalEnabled", cfg.globalEnabled ? 1 : 0);
    SetIniString("General", "GlobalToggleHotkey", cfg.globalToggleHotkey.name);
    SetIniString("General", "OverlayLockHotkey", cfg.overlayLockHotkey.name);
    SetIniInt("General", "DisableSTM32", cfg.disableSTM32 ? 1 : 0);
    SetIniInt("General", "AutoStart", cfg.autoStart ? 1 : 0);
    SetIniInt("General", "OpenDocOnStart", cfg.openDocOnStart ? 1 : 0);
    SetIniInt("General", "NotifyMode", cfg.notifyMode);
    SetIniInt("General", "NotifyDuration", cfg.notifyDuration);
    SetIniInt("General", "NotifyX", cfg.notifyX);
    SetIniInt("General", "NotifyY", cfg.notifyY);
    SetIniInt("General", "AutoCheckUpdate", cfg.autoCheckUpdate ? 1 : 0);
    SetIniInt("General", "RunningOverlayX", cfg.runningOverlayX);
    SetIniInt("General", "RunningOverlayY", cfg.runningOverlayY);
    SetIniInt("General", "RunningOverlayWidth", cfg.runningOverlayWidth);
    SetIniInt("General", "OverlayFontSize", cfg.overlayFontSize);
    SetIniInt("General", "AutoCheckUpdate", cfg.autoCheckUpdate ? 1 : 0);

    SetIniInt("Launch", "Enabled", cfg.launch.enabled ? 1 : 0);
    SetIniString("Launch", "Hotkey", cfg.launch.hotkey.name);
    SetIniInt("Launch", "Click", cfg.launch.click);
    {
        std::string keys;
        for (size_t i = 0; i < cfg.launch.loopKeys.size(); i++) {
            if (i > 0) keys += ",";
            keys += cfg.launch.loopKeys[i];
        }
        SetIniString("Launch", "LoopKeys", keys);
    }
    SetIniInt("Launch", "Delay1", cfg.launch.delay1);
    SetIniInt("Launch", "Delay2", cfg.launch.delay2);
    SetIniInt("Launch", "ReleaseDelay", cfg.launch.releaseDelay);
    SetIniInt("Launch", "RandRange", cfg.launch.randRange);
    SetIniInt("Launch", "PressEBeforeDelay", cfg.launch.pressEBeforeDelay);
    SetIniInt("Launch", "PressEHoldMs", cfg.launch.pressEHoldMs);
    SetIniInt("Launch", "PressEAfterDelay", cfg.launch.pressEAfterDelay);
    SetIniInt("Launch", "PressE", cfg.launch.pressE ? 1 : 0);

    SetIniInt("Throw", "Enabled", cfg.throwCfg.enabled ? 1 : 0);
    SetIniString("Throw", "Hotkey", cfg.throwCfg.hotkey.name);
    SetIniInt("Throw", "Delay1", cfg.throwCfg.delay1);
    SetIniInt("Throw", "Delay2", cfg.throwCfg.delay2);
    SetIniInt("Throw", "Delay3", cfg.throwCfg.delay3);
    SetIniInt("Throw", "Delay4", cfg.throwCfg.delay4);
    SetIniInt("Throw", "RandRange", cfg.throwCfg.randRange);
    SetIniInt("Throw", "DelayBeforeClick", cfg.throwCfg.delayBeforeClick);

    SetIniInt("Mount", "Enabled", cfg.mount.enabled ? 1 : 0);
    SetIniString("Mount", "Hotkey", cfg.mount.hotkey.name);
    SetIniInt("Mount", "Order", cfg.mount.order);
    SetIniString("Mount", "SlotKey", cfg.mount.slotKey);
    SetIniInt("Mount", "Delay1", cfg.mount.delay1);
    SetIniInt("Mount", "Delay2", cfg.mount.delay2);
    SetIniInt("Mount", "Delay3", cfg.mount.delay3);
    SetIniInt("Mount", "CtrlBeforeDelay", cfg.mount.ctrlBeforeDelay);
    SetIniInt("Mount", "WheelAfterDelay", cfg.mount.wheelAfterDelay);
    SetIniInt("Mount", "CtrlAfterDelay", cfg.mount.ctrlAfterDelay);
    SetIniInt("Mount", "SlotKeyHoldMs", cfg.mount.slotKeyHoldMs);
    SetIniInt("Mount", "RKeyHoldMs", cfg.mount.rKeyHoldMs);
    SetIniInt("Mount", "EndDelay", cfg.mount.endDelay);
    SetIniInt("Mount", "RandRange", cfg.mount.randRange);

    SetIniInt("Mount2", "Enabled", cfg.mount2.enabled ? 1 : 0);
    SetIniString("Mount2", "Hotkey", cfg.mount2.hotkey.name);
    SetIniInt("Mount2", "Order", cfg.mount2.order);
    SetIniString("Mount2", "SlotKey", cfg.mount2.slotKey);
    SetIniInt("Mount2", "Delay1", cfg.mount2.delay1);
    SetIniInt("Mount2", "Delay2", cfg.mount2.delay2);
    SetIniInt("Mount2", "Delay3", cfg.mount2.delay3);
    SetIniInt("Mount2", "CtrlBeforeDelay", cfg.mount2.ctrlBeforeDelay);
    SetIniInt("Mount2", "WheelAfterDelay", cfg.mount2.wheelAfterDelay);
    SetIniInt("Mount2", "CtrlAfterDelay", cfg.mount2.ctrlAfterDelay);
    SetIniInt("Mount2", "SlotKeyHoldMs", cfg.mount2.slotKeyHoldMs);
    SetIniInt("Mount2", "RKeyHoldMs", cfg.mount2.rKeyHoldMs);
    SetIniInt("Mount2", "EndDelay", cfg.mount2.endDelay);
    SetIniInt("Mount2", "RandRange", cfg.mount2.randRange);

    SetIniInt("Recall", "Enabled", cfg.recall.enabled ? 1 : 0);
    SetIniString("Recall", "Hotkey", cfg.recall.hotkey.name);
    SetIniInt("Recall", "Mode", cfg.recall.mode);
    SetIniString("Recall", "Key", cfg.recall.key);
    SetIniString("Recall", "EndKey", cfg.recall.endKey);
    {
        std::string keys;
        for (size_t i = 0; i < cfg.recall.loopKeys.size(); i++) {
            if (i > 0) keys += ",";
            keys += cfg.recall.loopKeys[i];
        }
        SetIniString("Recall", "LoopKeys", keys);
    }
    SetIniInt("Recall", "Delay1", cfg.recall.delay1);
    SetIniInt("Recall", "Delay2", cfg.recall.delay2);
    SetIniInt("Recall", "Delay3", cfg.recall.delay3);
    SetIniInt("Recall", "Delay4", cfg.recall.delay4);
    SetIniInt("Recall", "Delay5", cfg.recall.delay5);
    SetIniInt("Recall", "Delay6", cfg.recall.delay6);
    SetIniInt("Recall", "Delay7", cfg.recall.delay7);
    SetIniInt("Recall", "Delay8", cfg.recall.delay8);
    SetIniInt("Recall", "RandRange", cfg.recall.randRange);

    SetIniInt("AutoCapture", "Enabled", cfg.autoCapture.enabled ? 1 : 0);
    SetIniString("AutoCapture", "Hotkey", cfg.autoCapture.hotkey.name);
    SetIniInt("AutoCapture", "Resolution", cfg.autoCapture.resolution);
    SetIniString("AutoCapture", "SpiritModel", cfg.autoCapture.spiritModel);
    SetIniInt("AutoCapture", "FightConf", (int)(cfg.autoCapture.fightConfThreshold * 100));
    SetIniInt("AutoCapture", "FightNms", (int)(cfg.autoCapture.fightNmsThreshold * 100));
    SetIniInt("AutoCapture", "SpiritConf", (int)(cfg.autoCapture.spiritConfThreshold * 100));
    SetIniInt("AutoCapture", "SpiritNms", (int)(cfg.autoCapture.spiritNmsThreshold * 100));
    SetIniInt("AutoCapture", "SearchConf", (int)(cfg.autoCapture.searchConfThreshold * 100));
    SetIniInt("AutoCapture", "SearchNms", (int)(cfg.autoCapture.searchNmsThreshold * 100));
    SetIniInt("AutoCapture", "AlignX", cfg.autoCapture.alignThresholdX);
    SetIniInt("AutoCapture", "AlignY", cfg.autoCapture.alignThresholdY);
    SetIniInt("AutoCapture", "NearH", cfg.autoCapture.nearHeightThreshold);
    SetIniInt("AutoCapture", "MaxAlign", cfg.autoCapture.maxAlignIter);
    SetIniInt("AutoCapture", "MaxApproach", cfg.autoCapture.maxApproachIter);
    SetIniInt("AutoCapture", "MaxSearch", cfg.autoCapture.maxSearchIter);
    SetIniInt("AutoCapture", "WalkDur", cfg.autoCapture.walkDuration);
    SetIniInt("AutoCapture", "MoveDur", cfg.autoCapture.moveDuration);
    SetIniInt("AutoCapture", "SearchOff", cfg.autoCapture.searchOffset);
    SetIniInt("AutoCapture", "FC1X", cfg.autoCapture.fightClick1X);
    SetIniInt("AutoCapture", "FC1Y", cfg.autoCapture.fightClick1Y);
    SetIniInt("AutoCapture", "FC2X", cfg.autoCapture.fightClick2X);
    SetIniInt("AutoCapture", "FC2Y", cfg.autoCapture.fightClick2Y);
    SetIniInt("AutoCapture", "BX1", cfg.autoCapture.blockX1);
    SetIniInt("AutoCapture", "BY1", cfg.autoCapture.blockY1);
    SetIniInt("AutoCapture", "BX2", cfg.autoCapture.blockX2);
    SetIniInt("AutoCapture", "BY2", cfg.autoCapture.blockY2);

    SetIniInt("AutoClearBox", "Enabled", cfg.autoClearBox.enabled ? 1 : 0);
    SetIniString("AutoClearBox", "Hotkey", cfg.autoClearBox.hotkey.name);
    SetIniInt("AutoClearBox", "Resolution", cfg.autoClearBox.resolution);
    SetIniInt("AutoClearBox", "CX1", cfg.autoClearBox.clickX1);
    SetIniInt("AutoClearBox", "CY1", cfg.autoClearBox.clickY1);
    SetIniInt("AutoClearBox", "CX2", cfg.autoClearBox.clickX2);
    SetIniInt("AutoClearBox", "CY2", cfg.autoClearBox.clickY2);
    SetIniInt("AutoClearBox", "Align", cfg.autoClearBox.alignThreshold);
    SetIniInt("AutoClearBox", "MoveDur", cfg.autoClearBox.moveDuration);
    SetIniInt("AutoClearBox", "CruiseOff", cfg.autoClearBox.cruiseOffset);
    SetIniInt("AutoClearBox", "WalkDur", cfg.autoClearBox.walkDuration);
    SetIniInt("AutoClearBox", "SkillSlot", cfg.autoClearBox.skillSlot);
    SetIniInt("AutoClearBox", "SpiritSlot", cfg.autoClearBox.spiritSlot);
    SetIniInt("AutoClearBox", "JuNeng", cfg.autoClearBox.juNeng ? 1 : 0);
    SetIniInt("AutoClearBox", "SkillWaitMs", cfg.autoClearBox.skillWaitMs);
    SetIniInt("AutoClearBox", "CaptureWaitMs", cfg.autoClearBox.captureWaitMs);
    SetIniInt("AutoClearBox", "AlignRecover", cfg.autoClearBox.alignRecoverIter);
    SetIniInt("AutoClearBox", "AlignRecoverMul", cfg.autoClearBox.alignRecoverStepMul);
    SetIniInt("AutoClearBox", "RotateAngle", cfg.autoClearBox.rotateAngle);
    SetIniInt("AutoClearBox", "UseGpu", cfg.autoClearBox.useGpu ? 1 : 0);
    SetIniInt("AutoClearBox", "NearH", cfg.autoClearBox.nearHeightThreshold);
    SetIniInt("AutoClearBox", "MaxApproach", cfg.autoClearBox.maxApproachIter);

    SetIniInt("AutoRunMap", "Enabled", cfg.autoRunMap.enabled ? 1 : 0);
    SetIniString("AutoRunMap", "Hotkey", cfg.autoRunMap.hotkey.name);
    SetIniString("AutoRunMap", "LogicMapPath", cfg.autoRunMap.logicMapPath);
    SetIniString("AutoRunMap", "DisplayMapPath", cfg.autoRunMap.displayMapPath);
    SetIniString("AutoRunMap", "RouteJsonPath", cfg.autoRunMap.routeJsonPath);
    SetIniString("AutoRunMap", "AnchorsPath", cfg.autoRunMap.anchorsPath);
    SetIniInt("AutoRunMap", "MinimapX", cfg.autoRunMap.minimapX);
    SetIniInt("AutoRunMap", "MinimapY", cfg.autoRunMap.minimapY);
    SetIniInt("AutoRunMap", "MinimapW", cfg.autoRunMap.minimapW);
    SetIniInt("AutoRunMap", "MinimapH", cfg.autoRunMap.minimapH);
    SetIniInt("AutoRunMap", "SiftNFeatures", cfg.autoRunMap.siftNFeatures);
    SetIniInt("AutoRunMap", "MapNFeatures", cfg.autoRunMap.mapNFeatures);
    SetIniInt("AutoRunMap", "MatchRatio", (int)(cfg.autoRunMap.matchRatio * 100));
    SetIniInt("AutoRunMap", "MinMatchCount", cfg.autoRunMap.minMatchCount);
    SetIniInt("AutoRunMap", "RansacThreshold", (int)(cfg.autoRunMap.ransacThreshold * 10));
    SetIniInt("AutoRunMap", "LocalSearchRadius", cfg.autoRunMap.localSearchRadius);
    SetIniInt("AutoRunMap", "ForceRelocAfterLost", cfg.autoRunMap.forceRelocAfterLost);
    SetIniInt("AutoRunMap", "WaypointReachRadius", cfg.autoRunMap.waypointReachRadius);
    SetIniInt("AutoRunMap", "MoveIntervalMs", cfg.autoRunMap.moveIntervalMs);
    SetIniInt("AutoRunMap", "EnableMouseRotation", cfg.autoRunMap.enableMouseRotation ? 1 : 0);
    SetIniInt("AutoRunMap", "MouseRotSensitivity", cfg.autoRunMap.mouseRotationSensitivity);
    SetIniInt("AutoRunMap", "SelectedMarkType", cfg.autoRunMap.selectedMarkType);
    SetIniInt("AutoRunMap", "LoopRoute", cfg.autoRunMap.loopRoute ? 1 : 0);

    {
        std::string go;
        for (size_t i = 0; i < cfg.groupOrder.size(); i++) {
            if (i > 0) go += ",";
            go += cfg.groupOrder[i];
        }
        SetIniString("Scripts", "GroupOrder", go);
    }
    {
        std::string so;
        for (size_t i = 0; i < cfg.scriptOrder.size(); i++) {
            if (i > 0) so += ",";
            so += cfg.scriptOrder[i];
        }
        OutputDebugStringA(("SaveConfig: ScriptOrder=" + so + "\n").c_str());
        SetIniString("Scripts", "ScriptOrder", so);
    }
    {
        std::string cg;
        for (size_t i = 0; i < cfg.collapsedGroups.size(); i++) {
            if (i > 0) cg += ",";
            cg += cfg.collapsedGroups[i];
        }
        SetIniString("Scripts", "CollapsedGroups", cg);
    }

    SetIniInt("General", "RecordOverlayX", cfg.recordOverlayX);
    SetIniInt("General", "RecordOverlayY", cfg.recordOverlayY);
}

std::string ReadFileContent(const std::string& path) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return "";
    std::wstring wpath(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);
    std::ifstream f(wpath.c_str());
    if (!f.is_open()) return "";
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string ReadFileContentW(const std::wstring& wpath) {
    std::ifstream f(wpath.c_str());
    if (!f.is_open()) return "";
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void WriteFileContentW(const std::wstring& wpath, const std::string& content) {
    std::ofstream f(wpath.c_str(), std::ios::trunc);
    if (f.is_open()) f << content;
}

std::string ParseJsonString(const std::string& json, const std::string& key) {
    std::string search = "\"" + key + "\"";
    size_t pos = json.find(search);
    while (pos != std::string::npos) {
        size_t next = pos + search.size();
        while (next < json.size() && (json[next] == ' ' || json[next] == '\t')) next++;
        if (next < json.size() && json[next] == ':') break;
        pos = json.find(search, pos + 1);
    }
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + search.size());
    if (pos == std::string::npos) return "";
    pos++;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) pos++;
    if (pos >= json.size()) return "";
    if (json[pos] == '"') {
        pos++;
        size_t end = pos;
        while (end < json.size()) {
            if (json[end] == '\\' && end + 1 < json.size()) {
                end += 2;
                continue;
            }
            if (json[end] == '"') break;
            end++;
        }
        if (end == json.size()) return "";
        std::string result = json.substr(pos, end - pos);
        size_t backslash = result.find('\\');
        while (backslash != std::string::npos) {
            if (backslash + 1 < result.size()) {
                char next = result[backslash + 1];
                if (next == '\\') result.replace(backslash, 2, "\\");
                else if (next == '"') result.replace(backslash, 2, "\"");
                else if (next == 'n') result.replace(backslash, 2, "\n");
                else if (next == 'r') result.replace(backslash, 2, "\r");
                else if (next == 't') result.replace(backslash, 2, "\t");
                else backslash++;
            }
            backslash = result.find('\\', backslash + 1);
        }
        return result;
    }
    size_t end = pos;
    while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != '\n' && json[end] != '\r') end++;
    std::string val = json.substr(pos, end - pos);
    while (!val.empty() && (val.back() == ' ' || val.back() == '\t')) val.pop_back();
    return val;
}

int ParseJsonInt(const std::string& json, const std::string& key, int defVal) {
    std::string val = ParseJsonString(json, key);
    if (val.empty()) return defVal;
    try { return std::stoi(val); } catch (...) { return defVal; }
}

static bool ParseJsonBool(const std::string& json, const std::string& key, bool defVal) {
    std::string val = ParseJsonString(json, key);
    if (val.empty()) return defVal;
    return val == "true" || val == "1";
}

static void ParseConditionsArray(const std::string& obj, std::vector<ScriptCondition>& conditions) {
    conditions.clear();
    size_t pos = obj.find("\"conditions\"");
    if (pos == std::string::npos) return;
    pos = obj.find('[', pos);
    if (pos == std::string::npos) return;
    pos++;
    size_t objStart = std::string::npos;
    int braceDepth = 0;
    bool inQuote = false, escape = false;
    while (pos < obj.size()) {
        char c = obj[pos];
        if (escape) { escape = false; }
        else if (c == '\\') { escape = true; }
        else if (c == '"') { inQuote = !inQuote; }
        else if (!inQuote) {
            if (c == '{') {
                if (braceDepth == 0) objStart = pos;
                braceDepth++;
            } else if (c == '}') {
                braceDepth--;
                if (braceDepth == 0 && objStart != std::string::npos) {
                    std::string sub = obj.substr(objStart, pos - objStart + 1);
                    ScriptCondition sc;
                    sc.left = ParseJsonString(sub, "condLeft");
                    sc.op = ParseJsonString(sub, "condOp");
                    sc.right = ParseJsonString(sub, "condRight");
                    sc.not_ = ParseJsonBool(sub, "condNot", false);
                    sc.combineOp = ParseJsonString(sub, "combineOp");
                    sc.joinOp = ParseJsonString(sub, "joinOp");
                    ParseConditionsArray(sub, sc.conditions);
                    conditions.push_back(sc);
                    objStart = std::string::npos;
                }
            } else if (c == ']') {
                break;
            }
        }
        pos++;
    }
}

static void ParseRegions(const std::string& obj, std::vector<DetectRegion>& regions);

std::vector<ScriptAction> ParseActions(const std::string& json) {
    std::vector<ScriptAction> actions;
    size_t pos = json.find("\"actions\"");
    if (pos == std::string::npos) return actions;
    pos = json.find('[', pos);
    if (pos == std::string::npos) return actions;

    int depth = 1;
    pos++;
    size_t objStart = std::string::npos;
    bool inQuote = false;
    bool escape = false;

    while (pos < json.size() && depth > 0) {
        char c = json[pos];
        
        if (escape) {
            escape = false;
        } else if (c == '\\') {
            escape = true;
        } else if (c == '"') {
            inQuote = !inQuote;
        } else if (!inQuote) {
            if (c == '{') {
                if (depth == 1) objStart = pos;
                depth++;
            } else if (c == '}') {
                depth--;
                if (depth == 1 && objStart != std::string::npos) {
                    std::string obj = json.substr(objStart, pos - objStart + 1);
                    ScriptAction act;
                    act.type = ParseJsonString(obj, "type");
                    act.key = ParseJsonString(obj, "key");
                    act.comment = ParseJsonString(obj, "comment");  // 动作注释
                    act.enabled = ParseJsonInt(obj, "enabled", 1) != 0;  // 是否启用
                    act.holdMs = ParseJsonInt(obj, "holdMs", 40);   // 与 config.h 结构体默认值一致
                    act.delay = ParseJsonInt(obj, "delay", 0);
                    act.wheelDelta = ParseJsonInt(obj, "wheelDelta", 0);
                    act.x = ParseJsonString(obj, "x");
                    act.y = ParseJsonString(obj, "y");
                    act.moveMode = ParseJsonInt(obj, "moveMode", 2);   // 与 config.h 结构体默认值一致（平滑）
                    act.jitterAmplitude = ParseJsonInt(obj, "jitterAmplitude", 2);
                    act.pixelJitter = ParseJsonInt(obj, "pixelJitter", 10);
                    act.moveDuration = ParseJsonInt(obj, "moveDuration", 50);
                    act.randDelay = ParseJsonInt(obj, "randDelay", 5);   // 与 config.h 结构体默认值一致
                    std::string mf = ParseJsonString(obj, "mouseFlags");
                    if (!mf.empty()) try { act.mouseFlags = std::stoul(mf, nullptr, 0); } catch (...) {}
                    std::string md = ParseJsonString(obj, "mouseData");
                    if (!md.empty()) try { act.mouseData = std::stoul(md, nullptr, 0); } catch (...) {}

                    act.varName = ParseJsonString(obj, "varName");
                    act.varOp = ParseJsonString(obj, "varOp");
                    act.varValue = ParseJsonString(obj, "varValue");
                    act.varMin = ParseJsonInt(obj, "varMin", 0);
                    act.varMax = ParseJsonInt(obj, "varMax", 100);
                    act.varPrompt = ParseJsonString(obj, "varPrompt");
                    act.condition.left = ParseJsonString(obj, "condLeft");
                    act.condition.op = ParseJsonString(obj, "condOp");
                    act.condition.right = ParseJsonString(obj, "condRight");
                    act.condition.not_ = ParseJsonBool(obj, "condNot", false);
                    act.condition.combineOp = ParseJsonString(obj, "combineOp");
                    ParseConditionsArray(obj, act.condition.conditions);
                    act.caseValue = ParseJsonString(obj, "caseValue");
                    act.targetScript = ParseJsonString(obj, "targetScript");
                    act.loopCount = ParseJsonInt(obj, "loopCount", 0);
                    act.probability = ParseJsonInt(obj, "probability", 100);
                    act.dragEndX = ParseJsonString(obj, "dragEndX");
                    act.dragEndY = ParseJsonString(obj, "dragEndY");
                    act.syncMode = ParseJsonInt(obj, "syncMode", 0);
                    act.noOffset = ParseJsonInt(obj, "noOffset", 0);
                    act.text = ParseJsonString(obj, "text");
                    act.msgContent = ParseJsonString(obj, "msgContent");
                    act.notifyType = ParseJsonInt(obj, "notifyType", 0);
                    act.notifyServer = ParseJsonString(obj, "notifyServer");
                    act.notifyGroupId = ParseJsonString(obj, "notifyGroupId");
                    act.notifyAtUser = ParseJsonString(obj, "notifyAtUser");

                    act.templatePath = ParseJsonString(obj, "templatePath");
                    act.matchMode = ParseJsonInt(obj, "matchMode", 0);
                    {
                        std::string mt = ParseJsonString(obj, "matchThreshold");
                        if (!mt.empty()) { try { act.matchThreshold = std::stof(mt); } catch (...) { act.matchThreshold = 0.80f; } }
                    }
                    act.searchX = ParseJsonInt(obj, "searchX", 0);
                    act.searchY = ParseJsonInt(obj, "searchY", 0);
                    act.searchW = ParseJsonInt(obj, "searchW", 0);
                    act.searchH = ParseJsonInt(obj, "searchH", 0);
                    act.matchXVar = ParseJsonString(obj, "matchXVar");
                    act.matchYVar = ParseJsonString(obj, "matchYVar");
                    act.matchTolerance = ParseJsonInt(obj, "matchTolerance", 40);

                    act.detectAreaMode = ParseJsonInt(obj, "detectAreaMode", 0);
                    act.windowTitle = ParseJsonString(obj, "windowTitle");
                    act.targetStrategy = ParseJsonInt(obj, "targetStrategy", 0);
                    act.yoloModel = ParseJsonString(obj, "yoloModel");
                    act.yoloTargetClass = ParseJsonString(obj, "yoloTargetClass");
                    {
                        std::string yct = ParseJsonString(obj, "yoloConfThreshold");
                        if (!yct.empty()) { try { act.yoloConfThreshold = std::stof(yct); } catch (...) { act.yoloConfThreshold = 0.5f; } }
                    }
                    {
                        std::string ynt = ParseJsonString(obj, "yoloNmsThreshold");
                        if (!ynt.empty()) { try { act.yoloNmsThreshold = std::stof(ynt); } catch (...) { act.yoloNmsThreshold = 0.4f; } }
                    }
                    act.audioFile = ParseJsonString(obj, "audioFile");
                    act.audioVar = ParseJsonString(obj, "audioVar");
                    {
                        std::string at = ParseJsonString(obj, "audioThreshold");
                        if (!at.empty()) { try { act.audioThreshold = std::stof(at); } catch (...) { act.audioThreshold = 0.60f; } }
                    }
                    act.audioListenMs = ParseJsonInt(obj, "audioListenMs", 3000);

                    act.savePath = ParseJsonString(obj, "savePath");
                    act.filename = ParseJsonString(obj, "filename");
                    act.captureMode = ParseJsonInt(obj, "captureMode", 0);

                    size_t ckPos = obj.find("\"comboKeys\"");
                    if (ckPos != std::string::npos) {
                        size_t arrStart = obj.find('[', ckPos);
                        if (arrStart != std::string::npos) {
                            int arrDepth = 1;
                            size_t p = arrStart + 1;
                            bool arrInQuote = false;
                            bool arrEscape = false;
                            while (p < obj.size() && arrDepth > 0) {
                                char ac = obj[p];
                                if (arrEscape) {
                                    arrEscape = false;
                                } else if (ac == '\\') {
                                    arrEscape = true;
                                } else if (ac == '"') {
                                    arrInQuote = !arrInQuote;
                                } else if (!arrInQuote) {
                                    if (ac == '[') arrDepth++;
                                    else if (ac == ']') arrDepth--;
                                }
                                p++;
                            }
                            std::string arrContent = obj.substr(arrStart + 1, p - arrStart - 2);
                            size_t sp = 0;
                            while (sp < arrContent.size()) {
                                size_t q1 = arrContent.find('"', sp);
                                if (q1 == std::string::npos) break;
                                q1++;
                                size_t q2 = q1;
                                bool keyInQuote = true;
                                bool keyEscape = false;
                                while (q2 < arrContent.size() && keyInQuote) {
                                    char kc = arrContent[q2];
                                    if (keyEscape) {
                                        keyEscape = false;
                                    } else if (kc == '\\') {
                                        keyEscape = true;
                                    } else if (kc == '"') {
                                        keyInQuote = false;
                                        break;
                                    }
                                    q2++;
                                }
                                if (q2 == arrContent.size()) break;
                                std::string key = arrContent.substr(q1, q2 - q1);
                                size_t backslash = key.find('\\');
                                while (backslash != std::string::npos) {
                                    if (backslash + 1 < key.size()) {
                                        char next = key[backslash + 1];
                                        if (next == '\\') key.replace(backslash, 2, "\\");
                                        else if (next == '"') key.replace(backslash, 2, "\"");
                                        else if (next == 'n') key.replace(backslash, 2, "\n");
                                        else if (next == 'r') key.replace(backslash, 2, "\r");
                                        else if (next == 't') key.replace(backslash, 2, "\t");
                                        else backslash++;
                                    }
                                    backslash = key.find('\\', backslash + 1);
                                }
                                act.comboKeys.push_back(key);
                                sp = q2 + 1;
                            }
                        }
                    }

                    // 解析 scripts 数组 (randomRunScript)
                    size_t scPos = obj.find("\"scripts\"");
                    if (scPos != std::string::npos) {
                        size_t arrStart = obj.find('[', scPos);
                        if (arrStart != std::string::npos) {
                            int arrDepth = 1;
                            size_t p = arrStart + 1;
                            bool arrInQuote = false;
                            bool arrEscape = false;
                            while (p < obj.size() && arrDepth > 0) {
                                char ac = obj[p];
                                if (arrEscape) { arrEscape = false; }
                                else if (ac == '\\') { arrEscape = true; }
                                else if (ac == '"') { arrInQuote = !arrInQuote; }
                                else if (!arrInQuote) {
                                    if (ac == '[') arrDepth++;
                                    else if (ac == ']') arrDepth--;
                                }
                                p++;
                            }
                            std::string arrContent = obj.substr(arrStart + 1, p - arrStart - 2);
                            size_t sp = 0;
                            while (sp < arrContent.size()) {
                                size_t q1 = arrContent.find('"', sp);
                                if (q1 == std::string::npos) break;
                                q1++;
                                size_t q2 = q1;
                                bool inQ = true;
                                bool esc = false;
                                while (q2 < arrContent.size() && inQ) {
                                    char kc = arrContent[q2];
                                    if (esc) { esc = false; }
                                    else if (kc == '\\') { esc = true; }
                                    else if (kc == '"') { inQ = false; break; }
                                    q2++;
                                }
                                if (q2 == arrContent.size()) break;
                                act.scripts.push_back(arrContent.substr(q1, q2 - q1));
                                sp = q2 + 1;
                            }
                        }
                    }

                    ParseRegions(obj, act.regions);

                    if (!act.type.empty()) {
                        actions.push_back(act);
                    } else {
                        OutputDebugStringA(("ParseActions: skipped action with empty type, obj: " + obj.substr(0, 100) + "...\n").c_str());
                    }
                    objStart = std::string::npos;
                }
            } else if (c == '[') {
                depth++;
            } else if (c == ']') {
                depth--;
            }
        }
        pos++;
    }
    return actions;
}

void LoadScripts(AppConfig& cfg) {
    cfg.scripts.clear();
    std::string scriptsDir = GetScriptsPath();
    
    int wdlen = MultiByteToWideChar(CP_UTF8, 0, scriptsDir.c_str(), -1, nullptr, 0);
    std::wstring wScriptsDir(wdlen > 0 ? wdlen - 1 : 0, L'\0');
    if (wdlen > 0) MultiByteToWideChar(CP_UTF8, 0, scriptsDir.c_str(), -1, &wScriptsDir[0], wdlen);
    CreateDirectoryW(wScriptsDir.c_str(), nullptr);
    
    std::wstring searchPath = wScriptsDir + L"*.json";
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(searchPath.c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

            int utf8len = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, nullptr, 0, nullptr, nullptr);
            if (utf8len <= 0) continue;
            std::string utf8Name(utf8len - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, &utf8Name[0], utf8len, nullptr, nullptr);

            std::wstring fullPath = wScriptsDir + fd.cFileName;
            std::string content = ReadFileContentW(fullPath);
            if (content.empty()) continue;

            ScriptConfig sc;
            sc.filename = utf8Name;
            sc.displayName = ParseJsonString(content, "name");

            // 文件名与显示名同步：如果JSON中的name与文件名不一致，更新JSON
            std::string fileNameWithoutExt = utf8Name;
            size_t dotPos = fileNameWithoutExt.rfind('.');
            if (dotPos != std::string::npos) {
                fileNameWithoutExt = fileNameWithoutExt.substr(0, dotPos);
            }

            if (!sc.displayName.empty() && sc.displayName != fileNameWithoutExt) {
                // 用户手动改了文件名，同步到JSON
                sc.displayName = fileNameWithoutExt;
                // 更新JSON文件中的name字段
                size_t namePos = content.find("\"name\"");
                if (namePos != std::string::npos) {
                    size_t valueStart = content.find('"', namePos + 6);
                    size_t valueEnd = content.find('"', valueStart + 1);
                    if (valueStart != std::string::npos && valueEnd != std::string::npos) {
                        content = content.substr(0, valueStart + 1) + fileNameWithoutExt + content.substr(valueEnd);
                        // 写回文件
                        FILE* f = _wfopen(fullPath.c_str(), L"w");
                        if (f) {
                            fwrite(content.c_str(), 1, content.size(), f);
                            fclose(f);
                        }
                    }
                }
            }

            if (sc.displayName.empty()) sc.displayName = utf8Name;
            std::string jsonHotkey = ParseJsonString(content, "hotkey");
            if (!jsonHotkey.empty()) sc.hotkey = ParseHotkey(jsonHotkey);
            int jsonTrigger = ParseJsonInt(content, "triggerMode", 0);
            if (jsonTrigger >= 0 && jsonTrigger <= 3) sc.triggerMode = (ScriptConfig::TriggerMode)jsonTrigger;
            sc.randRange = ParseJsonInt(content, "randRange", 0);
            sc.loopCount = ParseJsonInt(content, "loopCount", 0);
            sc.active = ParseJsonInt(content, "active", 1) != 0;
            sc.group = ParseJsonString(content, "group");
            sc.recordW = ParseJsonInt(content, "recordW", 1920);
            sc.recordH = ParseJsonInt(content, "recordH", 1080);
            sc.coordMode = ParseJsonInt(content, "coordMode", 0);
            sc.coordProcess = ParseJsonString(content, "coordProcess");

            size_t varsPos = content.find("\"variables\"");
            if (varsPos != std::string::npos) {
                size_t arrStart = content.find('[', varsPos);
                if (arrStart != std::string::npos) {
                    int arrDepth = 1;
                    size_t p = arrStart + 1;
                    size_t varObjStart = std::string::npos;
                    while (p < content.size() && arrDepth > 0) {
                        if (content[p] == '{') {
                            if (arrDepth == 1) varObjStart = p;
                            arrDepth++;
                        } else if (content[p] == '}') {
                            arrDepth--;
                            if (arrDepth == 1 && varObjStart != std::string::npos) {
                                std::string varObj = content.substr(varObjStart, p - varObjStart + 1);
                                ScriptVariable sv;
                                sv.name = ParseJsonString(varObj, "name");
                                int t = ParseJsonInt(varObj, "type", 0);
                                sv.type = (t == 1) ? ScriptVariable::String : ScriptVariable::Int;
                                sv.defaultVal = ParseJsonString(varObj, "defaultVal");
                                if (!sv.name.empty()) sc.variables.push_back(sv);
                                varObjStart = std::string::npos;
                            }
                        } else if (content[p] == '[') {
                            arrDepth++;
                        }
                        p++;
                    }
                }
            }

            int triggerType = ParseJsonInt(content, "triggerType", 0);
            sc.trigger.type = (triggerType == 1) ? ScriptTrigger::Timer : ScriptTrigger::Hotkey;
            sc.trigger.timerInterval = ParseJsonInt(content, "timerInterval", 1000);
            sc.trigger.timerRepeat = ParseJsonInt(content, "timerRepeat", 1) != 0;

            sc.actions = ParseActions(content);
            cfg.scripts.push_back(sc);
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }

    // 调试：打印加载后的脚本列表
    DebugLog("LoadScripts: loaded " + std::to_string(cfg.scripts.size()) + " scripts");
    for (size_t i = 0; i < cfg.scripts.size(); i++) {
        DebugLog("  [" + std::to_string(i) + "] " + cfg.scripts[i].filename);
    }
    DebugLog("LoadScripts: scriptOrder has " + std::to_string(cfg.scriptOrder.size()) + " entries");
    for (size_t i = 0; i < cfg.scriptOrder.size(); i++) {
        DebugLog("  [" + std::to_string(i) + "] " + cfg.scriptOrder[i]);
    }

    // 先同步 scriptOrder（移除不存在的，添加新的）
    {
        DebugLog("LoadScripts: syncing scriptOrder BEFORE sort...");

        // 收集所有实际存在的脚本文件名
        std::set<std::string> existingFiles;
        for (const auto& sc : cfg.scripts) {
            existingFiles.insert(sc.filename);
        }

        size_t oldSize = cfg.scriptOrder.size();

        // 移除 scriptOrder 中不存在的脚本
        cfg.scriptOrder.erase(
            std::remove_if(cfg.scriptOrder.begin(), cfg.scriptOrder.end(),
                [&existingFiles](const std::string& fn) {
                    return existingFiles.find(fn) == existingFiles.end();
                }),
            cfg.scriptOrder.end());

        if (cfg.scriptOrder.size() != oldSize) {
            DebugLog("  Removed " + std::to_string(oldSize - cfg.scriptOrder.size()) + " non-existent entries");
        }

        // 添加新脚本到末尾（不在 scriptOrder 中的）
        std::set<std::string> orderSet(cfg.scriptOrder.begin(), cfg.scriptOrder.end());
        for (const auto& sc : cfg.scripts) {
            if (orderSet.find(sc.filename) == orderSet.end()) {
                DebugLog("  Adding new script: " + sc.filename);
                cfg.scriptOrder.push_back(sc.filename);
            }
        }

        DebugLog("LoadScripts: scriptOrder size after sync=" + std::to_string(cfg.scriptOrder.size()));
    }

    // 然后按照 scriptOrder 重新排序
    if (!cfg.scriptOrder.empty() && cfg.scripts.size() > 1) {
        std::map<std::string, size_t> orderMap;
        for (size_t i = 0; i < cfg.scriptOrder.size(); i++) {
            orderMap[cfg.scriptOrder[i]] = i;
        }
        std::stable_sort(cfg.scripts.begin(), cfg.scripts.end(),
            [&orderMap, &cfg](const ScriptConfig& a, const ScriptConfig& b) {
                auto itA = orderMap.find(a.filename);
                auto itB = orderMap.find(b.filename);
                size_t posA = (itA != orderMap.end()) ? itA->second : cfg.scriptOrder.size();
                size_t posB = (itB != orderMap.end()) ? itB->second : cfg.scriptOrder.size();
                return posA < posB;
            });

        // 调试：打印排序后的脚本列表
        DebugLog("LoadScripts: after sort:");
        for (size_t i = 0; i < cfg.scripts.size(); i++) {
            DebugLog("  [" + std::to_string(i) + "] " + cfg.scripts[i].filename);
        }
    }

    // 验证排序后 scriptOrder 和 scripts 的一致性
    OutputDebugStringA("LoadScripts: verifying consistency...\n");
    for (size_t i = 0; i < cfg.scripts.size() && i < cfg.scriptOrder.size(); i++) {
        if (cfg.scripts[i].filename != cfg.scriptOrder[i]) {
            OutputDebugStringA(("  MISMATCH at [" + std::to_string(i) + "]: scripts=" + cfg.scripts[i].filename + " scriptOrder=" + cfg.scriptOrder[i] + "\n").c_str());
        }
    }
}

static std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:   out += c; break;
        }
    }
    return out;
}

static void SerializeRegions(std::string& json, const std::vector<DetectRegion>& regions) {
    if (regions.empty()) return;
    json += ", \"regions\": [";
    for (size_t i = 0; i < regions.size(); i++) {
        if (i > 0) json += ", ";
        json += "{ \"x\": " + std::to_string(regions[i].x) +
                ", \"y\": " + std::to_string(regions[i].y) +
                ", \"w\": " + std::to_string(regions[i].w) +
                ", \"h\": " + std::to_string(regions[i].h) +
                ", \"exclude\": " + std::string(regions[i].exclude ? "true" : "false") + " }";
    }
    json += "]";
}

static void ParseRegions(const std::string& obj, std::vector<DetectRegion>& regions) {
    size_t rp = obj.find("\"regions\"");
    if (rp == std::string::npos) return;
    size_t arrStart = obj.find('[', rp);
    if (arrStart == std::string::npos) return;
    int depth = 1;
    size_t p = arrStart + 1;
    size_t itemStart = std::string::npos;
    while (p < obj.size() && depth > 0) {
        if (obj[p] == '{') {
            if (depth == 1) itemStart = p;
            depth++;
        } else if (obj[p] == '}') {
            depth--;
            if (depth == 1 && itemStart != std::string::npos) {
                std::string item = obj.substr(itemStart, p - itemStart + 1);
                DetectRegion r;
                r.x = ParseJsonInt(item, "x", 0);
                r.y = ParseJsonInt(item, "y", 0);
                r.w = ParseJsonInt(item, "w", 0);
                r.h = ParseJsonInt(item, "h", 0);
                std::string ex = ParseJsonString(item, "exclude");
                r.exclude = (ex == "true" || ex == "1");
                if (r.w > 0 && r.h > 0) regions.push_back(r);
                itemStart = std::string::npos;
            }
        } else if (obj[p] == '[') {
            depth++;
        }
        p++;
    }
}

void WriteScriptFullJson(const std::string& filename, const std::string& name, const std::string& hotkey, int triggerMode, int randRange, bool active, int loopCount, const std::vector<ScriptAction>& actions, const std::string& group, const std::vector<ScriptVariable>& variables, const ScriptTrigger& trigger, int recordW, int recordH, int coordMode, const std::string& coordProcess) {
    std::string scriptsDir = GetScriptsPath();
    int wdlen = MultiByteToWideChar(CP_UTF8, 0, scriptsDir.c_str(), -1, nullptr, 0);
    std::wstring wScriptsDir(wdlen > 0 ? wdlen - 1 : 0, L'\0');
    if (wdlen > 0) MultiByteToWideChar(CP_UTF8, 0, scriptsDir.c_str(), -1, &wScriptsDir[0], wdlen);

    int fnlen = MultiByteToWideChar(CP_UTF8, 0, filename.c_str(), -1, nullptr, 0);
    std::wstring wFilename(fnlen > 0 ? fnlen - 1 : 0, L'\0');
    if (fnlen > 0) MultiByteToWideChar(CP_UTF8, 0, filename.c_str(), -1, &wFilename[0], fnlen);

    std::wstring wFullPath = wScriptsDir + wFilename;

    std::string json = "{\n";
    json += "  \"name\": \"" + name + "\",\n";
    json += "  \"hotkey\": \"" + hotkey + "\",\n";
    json += "  \"triggerMode\": " + std::to_string(triggerMode) + ",\n";
    json += "  \"active\": " + std::to_string(active ? 1 : 0) + ",\n";
    json += "  \"randRange\": " + std::to_string(randRange) + ",\n";
    json += "  \"loopCount\": " + std::to_string(loopCount) + ",\n";
    json += "  \"recordW\": " + std::to_string(recordW) + ",\n";
    json += "  \"recordH\": " + std::to_string(recordH) + ",\n";
    json += "  \"coordMode\": " + std::to_string(coordMode) + ",\n";
    if (!coordProcess.empty()) json += "  \"coordProcess\": \"" + JsonEscape(coordProcess) + "\",\n";
    if (!group.empty()) json += "  \"group\": \"" + group + "\",\n";
    if (!variables.empty()) {
        json += "  \"variables\": [\n";
        for (size_t v = 0; v < variables.size(); v++) {
            const auto& var = variables[v];
            json += "    {\"name\": \"" + var.name + "\", \"type\": " + std::to_string(var.type == ScriptVariable::String ? 1 : 0) + ", \"defaultVal\": \"" + var.defaultVal + "\"}";
            if (v + 1 < variables.size()) json += ",";
            json += "\n";
        }
        json += "  ],\n";
    }
    json += "  \"triggerType\": " + std::to_string(trigger.type == ScriptTrigger::Timer ? 1 : 0) + ",\n";
    json += "  \"timerInterval\": " + std::to_string(trigger.timerInterval) + ",\n";
    json += "  \"timerRepeat\": " + std::to_string(trigger.timerRepeat ? 1 : 0) + ",\n";
    json += "  \"actions\": [\n";
    for (size_t i = 0; i < actions.size(); i++) {
        const auto& act = actions[i];
        const auto& t = act.type;
        json += "    {\"type\": \"" + t + "\"";
        if (!act.comment.empty()) json += ", \"comment\": \"" + JsonEscape(act.comment) + "\"";
        if (!act.enabled) json += ", \"enabled\": 0";
        if (!act.key.empty() && (t == "keyTap" || t == "keyDown" || t == "keyUp" || t == "comboKey")) json += ", \"key\": \"" + JsonEscape(act.key) + "\"";
        // holdMs 适用于 keyTap/comboKey/mouseClick/mouseClickAt
        if (t == "keyTap" || t == "comboKey" || t == "mouseClick" || t == "mouseClickAt") {
            if (act.holdMs != 40) json += ", \"holdMs\": " + std::to_string(act.holdMs);
        }
        if (t == "delay") {
            json += ", \"delay\": " + std::to_string(act.delay);
        }
        if (t == "mouseClick" || t == "mouseDblClick" || t == "mouseDown" || t == "mouseUp" || t == "mouseClickAt") {
            if (act.mouseFlags != 0) json += ", \"mouseFlags\": " + std::to_string(act.mouseFlags);
            if (act.mouseData != 0) json += ", \"mouseData\": " + std::to_string(act.mouseData);
        }
        if (t == "mouseWheel") {
            if (act.wheelDelta != 0) json += ", \"wheelDelta\": " + std::to_string(act.wheelDelta);
            if (!act.varValue.empty()) json += ", \"varValue\": \"" + JsonEscape(act.varValue) + "\"";
        }
        if (t == "mouseDrag") {
            if (!act.dragEndX.empty()) json += ", \"dragEndX\": \"" + JsonEscape(act.dragEndX) + "\"";
            if (!act.dragEndY.empty()) json += ", \"dragEndY\": \"" + JsonEscape(act.dragEndY) + "\"";
            if (act.mouseFlags != 0) json += ", \"mouseFlags\": " + std::to_string(act.mouseFlags);
            if (act.moveMode != 2) json += ", \"moveMode\": " + std::to_string(act.moveMode);
            if (act.moveDuration != 50) json += ", \"moveDuration\": " + std::to_string(act.moveDuration);
        }
        if (t == "randomRunScript") {
            if (!act.scripts.empty()) {
                json += ", \"scripts\": [";
                for (size_t k = 0; k < act.scripts.size(); k++) {
                    if (k > 0) json += ", ";
                    json += "\"" + JsonEscape(act.scripts[k]) + "\"";
                }
                json += "]";
            }
            if (act.syncMode != 0) json += ", \"syncMode\": " + std::to_string(act.syncMode);
        }
        if (t == "typeText") {
            if (!act.text.empty()) json += ", \"text\": \"" + JsonEscape(act.text) + "\"";
        }
        if (t == "clipboard") {
            if (!act.varOp.empty()) json += ", \"varOp\": \"" + JsonEscape(act.varOp) + "\"";
            if (!act.varName.empty()) json += ", \"varName\": \"" + JsonEscape(act.varName) + "\"";
            if (!act.varValue.empty()) json += ", \"varValue\": \"" + JsonEscape(act.varValue) + "\"";
        }
        if (t == "mouseMove" || t == "mouseMoveTo" || t == "mouseClickAt") {
            if (!act.x.empty() && act.x != "0") json += ", \"x\": \"" + JsonEscape(act.x) + "\"";
            if (!act.y.empty() && act.y != "0") json += ", \"y\": \"" + JsonEscape(act.y) + "\"";
            if (act.moveMode != 2) json += ", \"moveMode\": " + std::to_string(act.moveMode);
            if (act.jitterAmplitude != 2) json += ", \"jitterAmplitude\": " + std::to_string(act.jitterAmplitude);
            if (act.pixelJitter != 10) json += ", \"pixelJitter\": " + std::to_string(act.pixelJitter);
            if (act.moveDuration != 50) json += ", \"moveDuration\": " + std::to_string(act.moveDuration);
            if (act.noOffset != 0) json += ", \"noOffset\": " + std::to_string(act.noOffset);
        }
        if (act.randDelay != 5) json += ", \"randDelay\": " + std::to_string(act.randDelay);
        if (t == "comboKey" && !act.comboKeys.empty()) {
            json += ", \"comboKeys\": [";
            for (size_t k = 0; k < act.comboKeys.size(); k++) {
                if (k > 0) json += ", ";
                json += "\"" + JsonEscape(act.comboKeys[k]) + "\"";
            }
            json += "]";
        }
        if (t == "varSet" || t == "varCalc" || t == "varInc" || t == "varDec" || t == "varRandom" || t == "varInput" || t == "varImage" || t == "switch" || t == "yoloDetect") {
            if (!act.varName.empty()) json += ", \"varName\": \"" + JsonEscape(act.varName) + "\"";
        }
        if (t == "varCalc" && !act.varOp.empty()) json += ", \"varOp\": \"" + JsonEscape(act.varOp) + "\"";
        if ((t == "varSet" || t == "varCalc" || t == "varInc" || t == "varDec") && !act.varValue.empty()) json += ", \"varValue\": \"" + JsonEscape(act.varValue) + "\"";
        if (t == "varRandom") {
            if (act.varMin != 0) json += ", \"varMin\": " + std::to_string(act.varMin);
            if (act.varMax != 100) json += ", \"varMax\": " + std::to_string(act.varMax);
        }
        if (t == "varInput" && !act.varPrompt.empty()) json += ", \"varPrompt\": \"" + JsonEscape(act.varPrompt) + "\"";
        if ((t == "if" || t == "while") && !act.condition.left.empty()) json += ", \"condLeft\": \"" + JsonEscape(act.condition.left) + "\"";
        if ((t == "if" || t == "while") && !act.condition.op.empty()) json += ", \"condOp\": \"" + JsonEscape(act.condition.op) + "\"";
        if ((t == "if" || t == "while") && !act.condition.right.empty()) json += ", \"condRight\": \"" + JsonEscape(act.condition.right) + "\"";
        if ((t == "if" || t == "while") && act.condition.not_) json += ", \"condNot\": true";
        if ((t == "if" || t == "while") && !act.condition.combineOp.empty()) json += ", \"combineOp\": \"" + JsonEscape(act.condition.combineOp) + "\"";
        if ((t == "if" || t == "while") && !act.condition.conditions.empty()) {
            json += ", \"conditions\": [";
            for (size_t ci = 0; ci < act.condition.conditions.size(); ci++) {
                if (ci > 0) json += ",";
                std::function<void(std::string&, const ScriptCondition&)> saveCond;
                saveCond = [&saveCond](std::string& j, const ScriptCondition& sc) {
                    j += "{\"condLeft\":\"" + JsonEscape(sc.left) + "\"";
                    j += ",\"condOp\":\"" + JsonEscape(sc.op) + "\"";
                    j += ",\"condRight\":\"" + JsonEscape(sc.right) + "\"";
                    if (sc.not_) j += ",\"condNot\":true";
                    if (!sc.joinOp.empty()) j += ",\"joinOp\":\"" + JsonEscape(sc.joinOp) + "\"";
                    if (!sc.combineOp.empty() && !sc.conditions.empty()) {
                        j += ",\"combineOp\":\"" + JsonEscape(sc.combineOp) + "\"";
                        j += ",\"conditions\":[";
                        for (size_t ci2 = 0; ci2 < sc.conditions.size(); ci2++) {
                            if (ci2 > 0) j += ",";
                            saveCond(j, sc.conditions[ci2]);
                        }
                        j += "]";
                    }
                    j += "}";
                };
                saveCond(json, act.condition.conditions[ci]);
            }
            json += "]";
        }
        if ((t == "switchCase" || t == "switchDefault") && !act.caseValue.empty()) json += ", \"caseValue\": \"" + JsonEscape(act.caseValue) + "\"";
        if ((t == "runScript" || t == "stopScript") && !act.targetScript.empty()) json += ", \"targetScript\": \"" + JsonEscape(act.targetScript) + "\"";
        if (t == "loop" && act.loopCount > 0) json += ", \"loopCount\": " + std::to_string(act.loopCount);
        if (t == "notify") {
            if (act.notifyType != 0) json += ", \"notifyType\": " + std::to_string(act.notifyType);
            if (!act.msgContent.empty()) json += ", \"msgContent\": \"" + JsonEscape(act.msgContent) + "\"";
            if (act.notifyType == 1) {
                if (!act.notifyServer.empty()) json += ", \"notifyServer\": \"" + JsonEscape(act.notifyServer) + "\"";
                if (!act.notifyGroupId.empty()) json += ", \"notifyGroupId\": \"" + JsonEscape(act.notifyGroupId) + "\"";
                if (!act.notifyAtUser.empty()) json += ", \"notifyAtUser\": \"" + JsonEscape(act.notifyAtUser) + "\"";
            }
        }
        // 向后兼容：旧版 msgBox 类型转为 notify
        if (t == "msgBox") {
            json += ", \"notifyType\": 0";
            if (!act.msgContent.empty()) json += ", \"msgContent\": \"" + JsonEscape(act.msgContent) + "\"";
        }
        if (t == "varImage") {
            if (!act.templatePath.empty()) json += ", \"templatePath\": \"" + JsonEscape(act.templatePath) + "\"";
            if (act.matchMode != 0) json += ", \"matchMode\": " + std::to_string(act.matchMode);
            if (act.matchThreshold != 0.80f) {
                char tb[32]; snprintf(tb, sizeof(tb), "%.2f", act.matchThreshold);
                json += ", \"matchThreshold\": "; json += tb;
            }
            if (act.searchX != 0) json += ", \"searchX\": " + std::to_string(act.searchX);
            if (act.searchY != 0) json += ", \"searchY\": " + std::to_string(act.searchY);
            if (act.searchW != 0) json += ", \"searchW\": " + std::to_string(act.searchW);
            if (act.searchH != 0) json += ", \"searchH\": " + std::to_string(act.searchH);
            if (!act.matchXVar.empty()) json += ", \"matchXVar\": \"" + JsonEscape(act.matchXVar) + "\"";
            if (!act.matchYVar.empty()) json += ", \"matchYVar\": \"" + JsonEscape(act.matchYVar) + "\"";
            if (act.matchTolerance != 40) json += ", \"matchTolerance\": " + std::to_string(act.matchTolerance);
            if (act.detectAreaMode != 0) json += ", \"detectAreaMode\": " + std::to_string(act.detectAreaMode);
            if (!act.windowTitle.empty()) json += ", \"windowTitle\": \"" + JsonEscape(act.windowTitle) + "\"";
            SerializeRegions(json, act.regions);
        }
        if (t == "yoloDetect") {
            if (!act.yoloModel.empty()) json += ", \"yoloModel\": \"" + JsonEscape(act.yoloModel) + "\"";
            if (!act.yoloTargetClass.empty()) json += ", \"yoloTargetClass\": \"" + JsonEscape(act.yoloTargetClass) + "\"";
            if (act.yoloConfThreshold != 0.5f) {
                char tb[16]; snprintf(tb, sizeof(tb), "%.2f", act.yoloConfThreshold);
                json += ", \"yoloConfThreshold\": "; json += tb;
            }
            if (act.yoloNmsThreshold != 0.4f) {
                char tb[16]; snprintf(tb, sizeof(tb), "%.2f", act.yoloNmsThreshold);
                json += ", \"yoloNmsThreshold\": "; json += tb;
            }
            if (act.detectAreaMode != 0) json += ", \"detectAreaMode\": " + std::to_string(act.detectAreaMode);
            if (!act.windowTitle.empty()) json += ", \"windowTitle\": \"" + JsonEscape(act.windowTitle) + "\"";
            if (act.targetStrategy != 0) json += ", \"targetStrategy\": " + std::to_string(act.targetStrategy);
            if (act.searchX != 0) json += ", \"searchX\": " + std::to_string(act.searchX);
            if (act.searchY != 0) json += ", \"searchY\": " + std::to_string(act.searchY);
            if (act.searchW != 0) json += ", \"searchW\": " + std::to_string(act.searchW);
            if (act.searchH != 0) json += ", \"searchH\": " + std::to_string(act.searchH);
            SerializeRegions(json, act.regions);
        }
        if (t == "setDetectArea") {
            if (!act.varName.empty()) json += ", \"varName\": \"" + JsonEscape(act.varName) + "\"";
            if (act.detectAreaMode != 0) json += ", \"detectAreaMode\": " + std::to_string(act.detectAreaMode);
            if (!act.windowTitle.empty()) json += ", \"windowTitle\": \"" + JsonEscape(act.windowTitle) + "\"";
            if (act.searchX != 0) json += ", \"searchX\": " + std::to_string(act.searchX);
            if (act.searchY != 0) json += ", \"searchY\": " + std::to_string(act.searchY);
            if (act.searchW != 0) json += ", \"searchW\": " + std::to_string(act.searchW);
            if (act.searchH != 0) json += ", \"searchH\": " + std::to_string(act.searchH);
            SerializeRegions(json, act.regions);
        }
        if (t == "bringToFront") {
            if (!act.windowTitle.empty()) json += ", \"windowTitle\": \"" + JsonEscape(act.windowTitle) + "\"";
        }
        if (t == "audioDetect") {
            if (!act.audioFile.empty()) json += ", \"audioFile\": \"" + JsonEscape(act.audioFile) + "\"";
            if (act.audioThreshold != 0.60f) {
                char tb[16]; snprintf(tb, sizeof(tb), "%.2f", act.audioThreshold);
                json += ", \"audioThreshold\": "; json += tb;
            }
            if (act.audioListenMs != 3000) json += ", \"audioListenMs\": " + std::to_string(act.audioListenMs);
            if (!act.audioVar.empty()) json += ", \"audioVar\": \"" + JsonEscape(act.audioVar) + "\"";
        }
        if (t == "screenshot") {
            if (!act.savePath.empty()) json += ", \"savePath\": \"" + JsonEscape(act.savePath) + "\"";
            if (!act.filename.empty()) json += ", \"filename\": \"" + JsonEscape(act.filename) + "\"";
            if (act.captureMode != 0) json += ", \"captureMode\": " + std::to_string(act.captureMode);
        }
        if (act.probability != 100) {
            json += ", \"probability\": " + std::to_string(act.probability);
        }
        json += "}";
        if (i + 1 < actions.size()) json += ",";
        json += "\n";
    }
    json += "  ]\n";
    json += "}\n";

    WriteFileContentW(wFullPath, json);
}

void EnsureDefaultConfig() {
    if (GetFileAttributesW(GetConfigPathW().c_str()) == INVALID_FILE_ATTRIBUTES) {
        AppConfig cfg;
        cfg.globalToggleHotkey = ParseHotkey("F7");
        cfg.overlayLockHotkey = ParseHotkey("F11");
        cfg.launch.hotkey = ParseHotkey("XButton2");
        cfg.throwCfg.hotkey = ParseHotkey("XButton1");
        cfg.mount.hotkey = ParseHotkey("Down");
        cfg.mount2.enabled = false;
        cfg.recall.hotkey = ParseHotkey("MButton");
        // 自动化功能默认关闭
        cfg.autoCapture.enabled = false;
        cfg.autoClearBox.enabled = false;
        // 悬浮窗默认尺寸
        cfg.overlayFontSize = 18;
        cfg.runningOverlayWidth = 280;
        SaveConfig(cfg);
    }
}

void ResetToDefaultConfig() {
    AppConfig cfg;
    cfg.globalToggleHotkey = ParseHotkey("F7");
    cfg.overlayLockHotkey = ParseHotkey("F11");
    cfg.launch.hotkey = ParseHotkey("XButton2");
    cfg.throwCfg.hotkey = ParseHotkey("XButton1");
    cfg.mount.hotkey = ParseHotkey("Down");
    cfg.mount2.enabled = false;
    cfg.recall.hotkey = ParseHotkey("MButton");
    cfg.autoCapture.enabled = false;
    cfg.autoClearBox.enabled = false;
    cfg.overlayFontSize = 18;
    cfg.runningOverlayWidth = 280;
    SaveConfig(cfg);
}

std::vector<std::string> GetVerifyUrls() {
    return {};
}
