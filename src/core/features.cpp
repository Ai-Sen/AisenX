#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <thread>
#include <atomic>
#include <string>
#include <functional>

#include "features.h"
#include "input_sim.h"
#include "stm32_io.h"

extern AppConfig g_Config;

static void WriteFeatureLog(const std::string& msg) {
    if (!g_Config.debugMode) return;
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring logPath = exePath;
    size_t pos = logPath.find_last_of(L"\\/");
    if (pos != std::wstring::npos) logPath = logPath.substr(0, pos + 1);
    logPath += L"debug.log";
    SYSTEMTIME st;
    GetLocalTime(&st);
    char timeStr[32];
    snprintf(timeStr, sizeof(timeStr), "[%04d-%02d-%02d %02d:%02d:%02d.%03d]",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    FILE* fp = _wfopen(logPath.c_str(), L"a");
    if (fp) {
        fprintf(fp, "%s [Feature] %s\n", timeStr, msg.c_str());
        fclose(fp);
    }
}

std::atomic<bool> g_launchDown{false};
std::atomic<bool> g_throwDown{false};
std::atomic<bool> g_mountRunning{false};
std::atomic<int> g_pressCount{1};
std::atomic<bool> g_exiting{false};
std::atomic<bool> g_rButtonDuringLaunch{false};
std::string g_lastLaunchKey;
extern std::atomic<bool> g_IgnoreNextLButtonDown;
extern std::atomic<bool> g_IgnoreNextLButtonUp;

void RunAsync(std::function<void()> fn) {
    std::thread([fn]() {
        try { fn(); } catch (...) {}
    }).detach();
}

void HandleLaunchDown(const LaunchConfig& cfg) {
    if (g_launchDown.exchange(true)) return;
    g_rButtonDuringLaunch.store(false);
    WriteFeatureLog("Launch DOWN click=" + std::to_string(cfg.click));
    if (cfg.click == 1) {
        g_IgnoreNextLButtonDown.store(true);
        SendMouse(MOUSEEVENTF_LEFTDOWN);
    }
}

void HandleLaunchUp(const LaunchConfig& cfg) {
    if (!g_launchDown.exchange(false)) return;
    WriteFeatureLog("Launch UP pressE=" + std::to_string(cfg.pressE) + " loopKeys=" + std::to_string(cfg.loopKeys.size()));

    if (cfg.click == 1) {
        g_IgnoreNextLButtonUp.store(true);
        SendMouse(MOUSEEVENTF_LEFTUP);
    }
    Sleep(RandomRange(cfg.releaseDelay, cfg.randRange));

    if (cfg.pressE) {
        if (cfg.pressEBeforeDelay > 0) {
            Sleep(RandomRange(cfg.pressEBeforeDelay, cfg.randRange));
        }
        SendKeyName("e", true);
        Sleep(RandomRange(cfg.pressEHoldMs, cfg.randRange));
        SendKeyName("e", false);
        if (cfg.pressEAfterDelay > 0) {
            Sleep(RandomRange(cfg.pressEAfterDelay, cfg.randRange));
        }
    }

    int count = g_pressCount.fetch_add(1);

    // 如果按住期间按了右键，跳过本次数字键切换
    if (g_rButtonDuringLaunch.exchange(false)) {
        g_pressCount.store(count);  // 回退计数，下次继续从这个位置开始
        WriteFeatureLog("Launch: 右键跳过，保持位 " + std::to_string(count));
        return;
    }

    if (count > (int)cfg.loopKeys.size()) {
        g_pressCount.store(2);
        count = 1;
    }

    Sleep(RandomRange(cfg.delay1, cfg.randRange));

    std::string key = cfg.loopKeys[count - 1];
    WriteFeatureLog("Launch key=" + key + " count=" + std::to_string(count));
    if (key.size() == 1 && key[0] >= '0' && key[0] <= '9') {
        SendDigitScancodeTap(key, RandomRange(cfg.delay2, cfg.randRange));
    } else {
        SendKeyTap(key, RandomRange(cfg.delay2, cfg.randRange));
    }

    g_lastLaunchKey = key;
}

void HandleThrowDown(const ThrowConfig& cfg) {
    if (g_throwDown.exchange(true)) return;
    WriteFeatureLog("Throw DOWN delay1=" + std::to_string(cfg.delay1));
    Sleep(RandomRange(cfg.delay1, cfg.randRange));
    SendKeyName("e", true);
    Sleep(RandomRange(cfg.delay2, cfg.randRange));
    SendKeyName("e", false);
    Sleep(RandomRange(cfg.delayBeforeClick, cfg.randRange));
    g_IgnoreNextLButtonDown.store(true);
    SendMouse(MOUSEEVENTF_LEFTDOWN);
}

void HandleThrowUp(const ThrowConfig& cfg) {
    if (!g_throwDown.exchange(false)) return;
    WriteFeatureLog("Throw UP");
    g_IgnoreNextLButtonUp.store(true);
    SendMouse(MOUSEEVENTF_LEFTUP);
    Sleep(RandomRange(cfg.delay3, cfg.randRange));

    std::string key = g_lastLaunchKey.empty() ? "1" : g_lastLaunchKey;
    if (key.size() == 1 && key[0] >= '0' && key[0] <= '9') {
        SendDigitScancodeTap(key, RandomRange(cfg.delay4, cfg.randRange));
    } else {
        SendKeyName(key, true);
        Sleep(RandomRange(cfg.delay4, cfg.randRange));
        SendKeyName(key, false);
    }
}

void HandleMount(const MountConfig& cfg) {
    if (g_mountRunning.exchange(true)) return;
    WriteFeatureLog("Mount START slotKey=" + cfg.slotKey);

    auto R = [&](int base) { return RandomRange(base, cfg.randRange); };
    int wheelDir1 = (cfg.order == 1) ? -WHEEL_DELTA : WHEEL_DELTA;
    int wheelDir2 = (cfg.order == 1) ? WHEEL_DELTA : -WHEEL_DELTA;

    auto HoldTap = [&](const std::string& key, int holdMs) {
        SendKeyName(key, true);
        Sleep(holdMs);
        SendKeyName(key, false);
    };

    auto CtrlWheel = [&](int wheelDelta) {
        WriteFeatureLog("CtrlWheel START - wheelDelta=" + std::to_string(wheelDelta));

        // 按下 Ctrl - 使用单片机
        WriteFeatureLog("  Sending 'Ctrl' DOWN via SendKeyName");
        SendKeyName("Ctrl", true);
        Sleep(cfg.ctrlBeforeDelay);

        // 滚轮
        WriteFeatureLog("  Sending MouseWheel delta=" + std::to_string(wheelDelta));
        SendMouseWheel(wheelDelta);
        Sleep(cfg.wheelAfterDelay);

        // 松开 Ctrl - 使用单片机
        WriteFeatureLog("  Sending 'Ctrl' UP via SendKeyName");
        SendKeyName("Ctrl", false);
        Sleep(cfg.ctrlAfterDelay);

        WriteFeatureLog("CtrlWheel END");
    };

    // Step 1: Ctrl + 滚轮1
    WriteFeatureLog("Mount Step1 Ctrl+Wheel");
    CtrlWheel(wheelDir1);
    Sleep(R(cfg.delay1));

    // Step 2: slotKey
    WriteFeatureLog("Mount Step2 slotKey=" + cfg.slotKey);
    HoldTap(cfg.slotKey, cfg.slotKeyHoldMs);
    Sleep(R(cfg.delay2));

    // Step 3: R
    WriteFeatureLog("Mount Step3 R");
    HoldTap("r", cfg.rKeyHoldMs);
    Sleep(R(cfg.delay3));

    // Step 4: Ctrl + 滚轮2（反向）
    WriteFeatureLog("Mount Step4 Ctrl+Wheel(reverse)");
    CtrlWheel(wheelDir2);

    // Step 5: 延迟后按1
    WriteFeatureLog("Mount Step5 endDelay=" + std::to_string(cfg.endDelay));
    Sleep(R(cfg.endDelay));
    HoldTap("1", 50);

    WriteFeatureLog("Mount DONE");
    g_mountRunning = false;
}

void HandleRecall(const RecallConfig& cfg) {
    WriteFeatureLog("Recall START mode=" + std::to_string(cfg.mode) + " key=" + cfg.key);
    if (cfg.mode == 1) {
        WriteFeatureLog("Recall mode1 key=" + cfg.key + " endKey=" + cfg.endKey);
        Sleep(RandomRange(cfg.delay1, cfg.randRange));
        SendKeyName(cfg.key, true);
        Sleep(RandomRange(cfg.delay2, cfg.randRange));
        SendKeyName(cfg.key, false);
        Sleep(RandomRange(cfg.delay3, cfg.randRange));
        SendKeyName(cfg.endKey, true);
        Sleep(RandomRange(cfg.delay4, cfg.randRange));
        SendKeyName(cfg.endKey, false);
    } else {
        WriteFeatureLog("Recall mode2 loopKeys=" + std::to_string(cfg.loopKeys.size()));
        for (const auto& key : cfg.loopKeys) {
            WriteFeatureLog("Recall loop key=" + key);
            if (key.size() == 1 && key[0] >= '0' && key[0] <= '9') {
                SendDigitScancodeTap(key, RandomRange(cfg.delay5, cfg.randRange));
            } else {
                SendKeyTap(key);
            }
            g_IgnoreNextLButtonDown.store(true);
            SendMouse(MOUSEEVENTF_LEFTDOWN);
            Sleep(RandomRange(cfg.delay6, cfg.randRange));
            g_IgnoreNextLButtonUp.store(true);
            SendMouse(MOUSEEVENTF_LEFTUP);
            Sleep(RandomRange(cfg.delay7, cfg.randRange));
        }
        SendKeyName("1", true);
        Sleep(RandomRange(cfg.delay8, cfg.randRange));
        SendKeyName("1", false);
    }
    WriteFeatureLog("Recall DONE");
}

void SyncLaunchKey(const std::string& key) {
    g_lastLaunchKey = key;
}
