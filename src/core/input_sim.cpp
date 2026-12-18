#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <random>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include <atomic>
#include <mutex>

#include "input_sim.h"
#include "config.h"
#include "stm32_io.h"

static std::mt19937 g_rng(std::random_device{}());
static std::mutex g_inputMutex;
static bool g_stm32Enabled = true;

// Flag to indicate script is currently sending input
std::atomic<bool> g_ScriptSendingInput{false};

// Get Windows mouse speed: pixels per mickey for HID relative moves
static float GetPixelsPerMickey()
{
    int speed = 10;
    SystemParametersInfoW(SPI_GETMOUSESPEED, 0, &speed, 0);
    if (speed < 1) speed = 1;
    if (speed > 20) speed = 20;
    static const float table[21] = {
        0,        0.03125f, 0.0625f,  0.125f,   0.25f,
        0.5f,     0.75f,    1.0f,     1.5f,     2.0f,
        2.5f,     3.0f,     3.5f,     4.0f,     4.5f,
        5.0f,     5.5f,     6.0f,     6.5f,     7.0f,
        7.5f,
    };
    return table[speed];
}

void InputInit()
{
}

void InputShutdown()
{
}

void InputSetSTM32Mode(bool enable)
{
    std::lock_guard<std::mutex> lock(g_inputMutex);
    g_stm32Enabled = enable;
}

const char* InputGetModeName()
{
    return "配套HID硬件";
}

const char* InputGetLastUsedModeName()
{
    return "配套HID硬件";
}

int RandomRange(int base, int range) {
    if (range <= 0) return base;
    std::uniform_int_distribution<int> dist(-range, range);
    return base + dist(g_rng);
}

unsigned int KeyNameToScanCode(const std::string& name) {
    if (name.empty()) return 0;
    if (name.size() == 1) {
        char c = name[0];
        if (c >= '0' && c <= '9') {
            int digit = c - '0';
            return (digit == 0) ? 0x0B : (unsigned int)(digit + 1);
        }
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c >= 'A' && c <= 'Z') {
            return (unsigned int)MapVirtualKeyA((UINT)c, MAPVK_VK_TO_VSC);
        }
        return (unsigned int)MapVirtualKeyA(VkKeyScanA(c) & 0xFF, MAPVK_VK_TO_VSC);
    }
    if (name == "Esc")       return 0x01;
    if (name == "F1")  return 0x3B;
    if (name == "F2")  return 0x3C;
    if (name == "F3")  return 0x3D;
    if (name == "F4")  return 0x3E;
    if (name == "F5")  return 0x3F;
    if (name == "F6")  return 0x40;
    if (name == "F7")  return 0x41;
    if (name == "F8")  return 0x42;
    if (name == "F9")  return 0x43;
    if (name == "F10") return 0x44;
    if (name == "F11") return 0x57;
    if (name == "F12") return 0x58;
    if (name == "Tab")       return 0x0F;
    if (name == "CapsLock")  return 0x3A;
    if (name == "LShift")    return 0x2A;
    if (name == "RShift")    return 0x36;
    if (name == "Shift")     return 0x2A;
    if (name == "LCtrl")     return 0x1D;
    if (name == "RCtrl")     return 0x1D;
    if (name == "Ctrl")      return 0x1D;
    if (name == "LAlt")      return 0x38;
    if (name == "RAlt")      return 0x38;
    if (name == "Alt")       return 0x38;
    if (name == "Space")     return 0x39;
    if (name == "Enter")     return 0x1C;
    if (name == "NumEnter")  return 0x1C;
    if (name == "Backspace") return 0x0E;
    if (name == "Delete")    return 0x53;
    if (name == "Insert")    return 0x52;
    if (name == "Home")      return 0x47;
    if (name == "End")       return 0x4F;
    if (name == "PgUp")      return 0x49;
    if (name == "PgDn")      return 0x51;
    if (name == "Up")        return 0x48;
    if (name == "Down")      return 0x50;
    if (name == "Left")      return 0x4B;
    if (name == "Right")     return 0x4D;
    if (name == "Num0") return 0x52;
    if (name == "Num1") return 0x4F;
    if (name == "Num2") return 0x50;
    if (name == "Num3") return 0x51;
    if (name == "Num4") return 0x4B;
    if (name == "Num5") return 0x4C;
    if (name == "Num6") return 0x4D;
    if (name == "Num7") return 0x47;
    if (name == "Num8") return 0x48;
    if (name == "Num9") return 0x49;
    if (name == "Num*") return 0x37;
    if (name == "Num+") return 0x4E;
    if (name == "Num-") return 0x4A;
    if (name == "Num.") return 0x53;
    if (name == "Num/") return 0x35;
    if (name == "NumLock")    return 0x45;
    if (name == "PrintScreen") return 0x37;
    if (name == "ScrollLock")  return 0x46;
    if (name == "Pause")       return 0x45;
    if (name == "LWin")        return 0x5B;
    if (name == "RWin")        return 0x5C;
    if (name == "Apps")        return 0x5D;
    return (unsigned int)MapVirtualKeyA(VkKeyScanA(name[0]) & 0xFF, MAPVK_VK_TO_VSC);
}

unsigned int KeyNameToVirtualKey(const std::string& name) {
    if (name.empty()) return 0;
    if (name.size() == 1) {
        char c = name[0];
        if (c >= '0' && c <= '9') return (unsigned int)c;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c >= 'A' && c <= 'Z') return (unsigned int)c;
        SHORT vk = VkKeyScanA(c);
        if (vk != -1) return (unsigned int)(vk & 0xFF);
        return 0;
    }
    if (name == "Esc")       return VK_ESCAPE;
    if (name == "Tab")       return VK_TAB;
    if (name == "CapsLock")  return VK_CAPITAL;
    if (name == "LShift")    return VK_LSHIFT;
    if (name == "RShift")    return VK_RSHIFT;
    if (name == "Shift")     return VK_SHIFT;
    if (name == "LCtrl")     return VK_LCONTROL;
    if (name == "RCtrl")     return VK_RCONTROL;
    if (name == "Ctrl")      return VK_CONTROL;
    if (name == "LAlt")      return VK_LMENU;
    if (name == "RAlt")      return VK_RMENU;
    if (name == "Alt")       return VK_MENU;
    if (name == "Space")     return VK_SPACE;
    if (name == "Enter")     return VK_RETURN;
    if (name == "NumEnter")  return VK_RETURN;
    if (name == "Backspace") return VK_BACK;
    if (name == "Delete")    return VK_DELETE;
    if (name == "Insert")    return VK_INSERT;
    if (name == "Home")      return VK_HOME;
    if (name == "End")       return VK_END;
    if (name == "PgUp")      return VK_PRIOR;
    if (name == "PgDn")      return VK_NEXT;
    if (name == "Up")        return VK_UP;
    if (name == "Down")      return VK_DOWN;
    if (name == "Left")      return VK_LEFT;
    if (name == "Right")     return VK_RIGHT;
    if (name == "Num0") return VK_NUMPAD0;
    if (name == "Num1") return VK_NUMPAD1;
    if (name == "Num2") return VK_NUMPAD2;
    if (name == "Num3") return VK_NUMPAD3;
    if (name == "Num4") return VK_NUMPAD4;
    if (name == "Num5") return VK_NUMPAD5;
    if (name == "Num6") return VK_NUMPAD6;
    if (name == "Num7") return VK_NUMPAD7;
    if (name == "Num8") return VK_NUMPAD8;
    if (name == "Num9") return VK_NUMPAD9;
    if (name == "Num*") return VK_MULTIPLY;
    if (name == "Num+") return VK_ADD;
    if (name == "Num-") return VK_SUBTRACT;
    if (name == "Num.") return VK_DECIMAL;
    if (name == "Num/") return VK_DIVIDE;
    if (name == "NumLock")     return VK_NUMLOCK;
    if (name == "PrintScreen") return VK_SNAPSHOT;
    if (name == "ScrollLock")  return VK_SCROLL;
    if (name == "Pause")       return VK_PAUSE;
    if (name == "LWin")        return VK_LWIN;
    if (name == "RWin")        return VK_RWIN;
    if (name == "Apps")        return VK_APPS;
    if (name[0] == 'F' && name.size() >= 2) {
        int n = atoi(name.c_str() + 1);
        if (n >= 1 && n <= 24) return (unsigned int)(VK_F1 + n - 1);
    }
    return 0;
}

Hotkey ParseHotkey(const std::string& name) {
    Hotkey hk;
    hk.name = name;
    std::string mainKey = name;
    size_t plusPos = name.rfind('+');
    if (plusPos != std::string::npos && plusPos + 1 < name.size()) {
        std::string modPart = name.substr(0, plusPos);
        mainKey = name.substr(plusPos + 1);
        size_t start = 0;
        while (start < modPart.size()) {
            size_t next = modPart.find('+', start);
            std::string mod = (next == std::string::npos) ? modPart.substr(start) : modPart.substr(start, next - start);
            if (!mod.empty()) hk.modifiers.push_back(mod);
            if (next == std::string::npos) break;
            start = next + 1;
        }
    }
    if (mainKey == "LButton")   { hk.type = Hotkey::Mouse; hk.mouseMessage = WM_LBUTTONDOWN; }
    else if (mainKey == "RButton")  { hk.type = Hotkey::Mouse; hk.mouseMessage = WM_RBUTTONDOWN; }
    else if (mainKey == "MButton")  { hk.type = Hotkey::Mouse; hk.mouseMessage = WM_MBUTTONDOWN; }
    else if (mainKey == "XButton1") { hk.type = Hotkey::Mouse; hk.mouseMessage = WM_XBUTTONDOWN; hk.scanCode = 1; }
    else if (mainKey == "XButton2") { hk.type = Hotkey::Mouse; hk.mouseMessage = WM_XBUTTONDOWN; hk.scanCode = 2; }
    else if (mainKey == "WheelUp")   { hk.type = Hotkey::WheelUp; }
    else if (mainKey == "WheelDown") { hk.type = Hotkey::WheelDown; }
    else {
        hk.type = Hotkey::Keyboard;
        hk.scanCode = KeyNameToScanCode(mainKey);
    }
    return hk;
}

// ===== Key Input (STM32 Only) =====

// 脚本发送输入的时间戳（用于在钩子中过滤脚本按键）
static std::atomic<DWORD> g_ScriptInputTick{0};
static const DWORD SCRIPT_INPUT_WINDOW_MS = 20; // 20ms窗口（原50ms太长，会吞掉用户真实按键）

bool IsScriptSendingInput()
{
    DWORD tick = g_ScriptInputTick.load();
    if (tick == 0) return false;
    return (GetTickCount() - tick) < SCRIPT_INPUT_WINDOW_MS;
}

void SendScan(unsigned int scanCode, bool down)
{
    if (!g_stm32Enabled || !STM32_IsOpen()) return;
    g_ScriptSendingInput.store(true);
    g_ScriptInputTick.store(GetTickCount());
    if (down) STM32_KeyboardDownScan(scanCode);
    else STM32_KeyboardUpScan(scanCode);
    // 延迟清除标志，确保钩子能检测到
    // 不立即清除，让IsScriptSendingInput()通过时间窗口判断
}

void SendVirtualKey(unsigned int vkCode, bool down)
{
    if (!g_stm32Enabled || !STM32_IsOpen()) return;
    g_ScriptSendingInput.store(true);
    g_ScriptInputTick.store(GetTickCount());
    if (down) STM32_KeyboardDown(vkCode);
    else STM32_KeyboardUp(vkCode);
    // 延迟清除标志，确保钩子能检测到
}

void SendKeyName(const std::string& key, bool down)
{
    // Right modifiers and NumEnter use distinct HID usage IDs;
    // send via SendScan (KD,S:XX) since the firmware maps VK codes to left-side keys only.
    if (key == "RShift")   { SendVirtualKey(VK_SHIFT, down); return; }
    if (key == "RCtrl")    { SendScan(0xE4, down); return; }
    if (key == "RAlt")     { SendScan(0xE6, down); return; }
    if (key == "NumEnter") { SendScan(0x58, down); return; }
    unsigned int vk = KeyNameToVirtualKey(key);
    if (vk) SendVirtualKey(vk, down);
}

void SendKeyTap(const std::string& key, int holdMs)
{
    if (key == "RShift")   { SendVirtualKey(VK_SHIFT, true); if (holdMs > 0) Sleep(holdMs); SendVirtualKey(VK_SHIFT, false); return; }
    if (key == "RCtrl")    { SendScan(0xE4, true); if (holdMs > 0) Sleep(holdMs); SendScan(0xE4, false); return; }
    if (key == "RAlt")     { SendScan(0xE6, true); if (holdMs > 0) Sleep(holdMs); SendScan(0xE6, false); return; }
    if (key == "NumEnter") { SendScan(0x58, true); if (holdMs > 0) Sleep(holdMs); SendScan(0x58, false); return; }
    unsigned int vk = KeyNameToVirtualKey(key);
    if (!vk) return;
    SendVirtualKey(vk, true);
    if (holdMs > 0) Sleep(holdMs);
    SendVirtualKey(vk, false);
}

void SendDigitScancodeTap(const std::string& key, int holdMs)
{
    unsigned int vk = KeyNameToVirtualKey(key);
    if (!vk) {
        if (key.size() == 1) {
            char c = key[0];
            if (c >= '0' && c <= '9') vk = (unsigned int)c;
            else vk = (unsigned int)(VkKeyScanA(c) & 0xFF);
        }
    }
    if (vk) {
        SendVirtualKey(vk, true);
        if (holdMs > 0) Sleep(holdMs);
        SendVirtualKey(vk, false);
    }
}

// ===== Mouse Input (STM32 Only) =====

void SendMouse(unsigned long flags, unsigned long mouseData)
{
    if (!g_stm32Enabled || !STM32_IsOpen()) return;
    if (flags & MOUSEEVENTF_LEFTDOWN)   STM32_MouseDown(0x01);
    if (flags & MOUSEEVENTF_LEFTUP)     STM32_MouseUp(0x01);
    if (flags & MOUSEEVENTF_RIGHTDOWN)  STM32_MouseDown(0x02);
    if (flags & MOUSEEVENTF_RIGHTUP)    STM32_MouseUp(0x02);
    if (flags & MOUSEEVENTF_MIDDLEDOWN) STM32_MouseDown(0x04);
    if (flags & MOUSEEVENTF_MIDDLEUP)   STM32_MouseUp(0x04);
    if (flags & MOUSEEVENTF_WHEEL) STM32_MouseWheel((short)mouseData);
}

void SendMouseWheel(int delta)
{
    if (!g_stm32Enabled || !STM32_IsOpen()) return;
    STM32_MouseWheel((short)delta);
}

void SendMouseMoveTo(int x, int y)
{
    float ppm = GetPixelsPerMickey();
    const int MAX_CORRECTIONS = 10;
    int prevDist = 0x7FFFFFFF;
    for (int attempt = 0; attempt < MAX_CORRECTIONS; attempt++) {
        POINT before;
        GetCursorPos(&before);
        int remainX = x - before.x;
        int remainY = y - before.y;
        int dist = abs(remainX) + abs(remainY);
        if (dist <= 2) break;
        if (dist >= prevDist) break;
        prevDist = dist;
        int totalDx = (int)(remainX / ppm);
        int totalDy = (int)(remainY / ppm);
        if (totalDx == 0 && totalDy == 0 && (remainX != 0 || remainY != 0)) {
            totalDx = (remainX > 0) ? 1 : (remainX < 0) ? -1 : 0;
            totalDy = (remainY > 0) ? 1 : (remainY < 0) ? -1 : 0;
        }
        int sentDx = totalDx;
        int sentDy = totalDy;
        while (totalDx != 0 || totalDy != 0) {
            int sx = (totalDx > 127) ? 127 : (totalDx < -127) ? -127 : totalDx;
            int sy = (totalDy > 127) ? 127 : (totalDy < -127) ? -127 : totalDy;
            STM32_MouseMove(sx, sy);
            totalDx -= sx;
            totalDy -= sy;
        }
        Sleep(15);
        POINT after;
        GetCursorPos(&after);
        int actualX = after.x - before.x;
        int actualY = after.y - before.y;
        if (abs(sentDx) > 2 && abs(actualX) > 1) {
            float newPpm = (float)actualX / (float)sentDx;
            ppm = ppm * 0.5f + newPpm * 0.5f;
        } else if (abs(sentDy) > 2 && abs(actualY) > 1) {
            float newPpm = (float)actualY / (float)sentDy;
            ppm = ppm * 0.5f + newPpm * 0.5f;
        }
    }
}

void SendMouseMoveToJitter(int x, int y, int amplitude)
{
    POINT start;
    GetCursorPos(&start);
    int dx = x - start.x;
    int dy = y - start.y;
    double dist = sqrt((double)(dx * dx + dy * dy));
    if (dist < 5) {
        SendMouseMoveTo(x, y);
        return;
    }
    int stepPx = 15;
    int numSteps = std::max(2, (int)(dist / stepPx));
    int amp = (amplitude > 0) ? amplitude : 2;
    std::uniform_int_distribution<int> jitterGen(-amp, amp);
    float ppm = GetPixelsPerMickey();
    for (int i = 1; i <= numSteps; i++) {
        double t = (double)i / numSteps;
        int targetX = start.x + (int)round(dx * t);
        int targetY = start.y + (int)round(dy * t);
        if (i < numSteps) {
            targetX += jitterGen(g_rng);
            targetY += jitterGen(g_rng);
        }
        POINT actual;
        GetCursorPos(&actual);
        int rdx = (int)((targetX - actual.x) / ppm);
        int rdy = (int)((targetY - actual.y) / ppm);
        rdx = (rdx > 127) ? 127 : (rdx < -127) ? -127 : rdx;
        rdy = (rdy > 127) ? 127 : (rdy < -127) ? -127 : rdy;
        if (rdx == 0 && rdy == 0 && (targetX != actual.x || targetY != actual.y)) {
            rdx = (targetX > actual.x) ? 1 : (targetX < actual.x) ? -1 : 0;
            rdy = (targetY > actual.y) ? 1 : (targetY < actual.y) ? -1 : 0;
        }
        STM32_MouseMove(rdx, rdy);
    }
    Sleep(5);
    POINT cur;
    GetCursorPos(&cur);
    if (abs(cur.x - x) > 1 || abs(cur.y - y) > 1) {
        SendMouseMoveTo(x, y);
    }
}

void SendMouseMoveRel(int dx, int dy)
{
    float ppm = GetPixelsPerMickey();
    POINT cur;
    GetCursorPos(&cur);
    int targetX = cur.x + dx;
    int targetY = cur.y + dy;
    const int MAX_CORRECTIONS = 10;
    int prevDist = 0x7FFFFFFF;
    for (int attempt = 0; attempt < MAX_CORRECTIONS; attempt++) {
        POINT before;
        GetCursorPos(&before);
        int remainX = targetX - before.x;
        int remainY = targetY - before.y;
        int dist = abs(remainX) + abs(remainY);
        if (dist <= 2) break;
        if (dist >= prevDist) break;
        prevDist = dist;
        int totalDx = (int)(remainX / ppm);
        int totalDy = (int)(remainY / ppm);
        if (totalDx == 0 && totalDy == 0 && (remainX != 0 || remainY != 0)) {
            totalDx = (remainX > 0) ? 1 : (remainX < 0) ? -1 : 0;
            totalDy = (remainY > 0) ? 1 : (remainY < 0) ? -1 : 0;
        }
        int sentDx = totalDx;
        int sentDy = totalDy;
        while (totalDx != 0 || totalDy != 0) {
            int stepX = (totalDx > 127) ? 127 : (totalDx < -127) ? -127 : totalDx;
            int stepY = (totalDy > 127) ? 127 : (totalDy < -127) ? -127 : totalDy;
            STM32_MouseMove(stepX, stepY);
            totalDx -= stepX;
            totalDy -= stepY;
        }
        Sleep(15);
        POINT after;
        GetCursorPos(&after);
        int actualX = after.x - before.x;
        int actualY = after.y - before.y;
        if (abs(sentDx) > 2 && abs(actualX) > 1) {
            float newPpm = (float)actualX / (float)sentDx;
            ppm = ppm * 0.5f + newPpm * 0.5f;
        } else if (abs(sentDy) > 2 && abs(actualY) > 1) {
            float newPpm = (float)actualY / (float)sentDy;
            ppm = ppm * 0.5f + newPpm * 0.5f;
        }
    }
}

void SendMouseSmoothMove(int x, int y, int durationMs, bool jitter)
{
    POINT cur;
    GetCursorPos(&cur);
    int dx = x - cur.x;
    int dy = y - cur.y;
    double dist = sqrt((double)(dx * dx + dy * dy));
    if (dist < 3) { SendMouseMoveTo(x, y); return; }
    static bool seeded = false;
    if (!seeded) { srand((unsigned int)time(nullptr) ^ (unsigned int)GetCurrentThreadId()); seeded = true; }
    int steps = std::max(3, durationMs / 5);
    float ppm = GetPixelsPerMickey();
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / (float)steps;
        float et = t * t * (3.0f - 2.0f * t);
        int targetX = cur.x + (int)(dx * et);
        int targetY = cur.y + (int)(dy * et);
        if (jitter && i < steps) {
            targetX += (rand() % 11) - 5;
            targetY += (rand() % 11) - 5;
        }
        POINT actual;
        GetCursorPos(&actual);
        int rdx = (int)((targetX - actual.x) / ppm);
        int rdy = (int)((targetY - actual.y) / ppm);
        if (rdx == 0 && rdy == 0 && (targetX != actual.x || targetY != actual.y)) {
            rdx = (targetX > actual.x) ? 1 : (targetX < actual.x) ? -1 : 0;
            rdy = (targetY > actual.y) ? 1 : (targetY < actual.y) ? -1 : 0;
        }
        rdx = (rdx > 127) ? 127 : (rdx < -127) ? -127 : rdx;
        rdy = (rdy > 127) ? 127 : (rdy < -127) ? -127 : rdy;
        STM32_MouseMove(rdx, rdy);
        Sleep(3);
    }
    Sleep(10);
    POINT finalPos;
    GetCursorPos(&finalPos);
    if (abs(finalPos.x - x) > 2 || abs(finalPos.y - y) > 2) {
        SendMouseMoveTo(x, y);
    }
}
