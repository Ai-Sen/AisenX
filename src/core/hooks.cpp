#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <string>
#include <vector>
#include <cstdio>

#include "globals.h"
#include "config.h"
#include "input_sim.h"
#include "features.h"
#include "auto_run_map.h"
#include "HookBridge.h"

static HHOOK g_MouseHook   = nullptr;
static HHOOK g_KeyboardHook = nullptr;

static bool IsHotkeyMouseDown(const Hotkey& hk, WPARAM wParam, MSLLHOOKSTRUCT* ms)
{
    if (hk.type != Hotkey::Mouse) return false;
    if (hk.name == "LButton")  return wParam == WM_LBUTTONDOWN;
    if (hk.name == "RButton")  return wParam == WM_RBUTTONDOWN;
    if (hk.name == "MButton")  return wParam == WM_MBUTTONDOWN;
    if (hk.name == "XButton1") return wParam == WM_XBUTTONDOWN && HIWORD(ms->mouseData) == XBUTTON1;
    if (hk.name == "XButton2") return wParam == WM_XBUTTONDOWN && HIWORD(ms->mouseData) == XBUTTON2;
    return false;
}

static bool IsHotkeyMouseUp(const Hotkey& hk, WPARAM wParam, MSLLHOOKSTRUCT* ms)
{
    if (hk.type != Hotkey::Mouse) return false;
    if (hk.name == "LButton")  return wParam == WM_LBUTTONUP;
    if (hk.name == "RButton")  return wParam == WM_RBUTTONUP;
    if (hk.name == "MButton")  return wParam == WM_MBUTTONUP;
    if (hk.name == "XButton1") return wParam == WM_XBUTTONUP && HIWORD(ms->mouseData) == XBUTTON1;
    if (hk.name == "XButton2") return wParam == WM_XBUTTONUP && HIWORD(ms->mouseData) == XBUTTON2;
    return false;
}

static bool IsHotkeyWheel(const Hotkey& hk, WPARAM wParam, MSLLHOOKSTRUCT* ms)
{
    if (wParam != WM_MOUSEWHEEL) return false;
    if (hk.type == Hotkey::WheelUp)   return (SHORT)HIWORD(ms->mouseData) > 0;
    if (hk.type == Hotkey::WheelDown) return (SHORT)HIWORD(ms->mouseData) < 0;
    return false;
}

static bool IsModifierKeyDown(const std::string& mod)
{
    unsigned int vk = KeyNameToVirtualKey(mod);
    if (vk == 0) return false;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

static bool AreAllModifiersDown(const Hotkey& hk)
{
    for (const auto& mod : hk.modifiers) {
        if (!IsModifierKeyDown(mod)) return false;
    }
    return true;
}

static bool IsAnyModifierReleased(const Hotkey& hk)
{
    for (const auto& mod : hk.modifiers) {
        if (!IsModifierKeyDown(mod)) return true;
    }
    return false;
}

static bool IsHotkeyKeyDown(const Hotkey& hk, WPARAM wParam, KBDLLHOOKSTRUCT* kb)
{
    if (hk.type != Hotkey::Keyboard) return false;
    if (wParam != WM_KEYDOWN && wParam != WM_SYSKEYDOWN) return false;
    // Extract main key from hk.name (e.g., "Ctrl+D" -> "D")
    std::string mainKey = hk.name;
    size_t plusPos = mainKey.rfind('+');
    if (plusPos != std::string::npos && plusPos + 1 < mainKey.size()) {
        mainKey = mainKey.substr(plusPos + 1);
    }
    if ((unsigned int)kb->vkCode != KeyNameToVirtualKey(mainKey)) return false;
    if (!hk.modifiers.empty() && !AreAllModifiersDown(hk)) return false;
    return true;
}

static bool IsHotkeyKeyUp(const Hotkey& hk, WPARAM wParam, KBDLLHOOKSTRUCT* kb)
{
    if (hk.type != Hotkey::Keyboard) return false;
    if (wParam != WM_KEYUP && wParam != WM_SYSKEYUP) return false;
    if (!hk.modifiers.empty()) {
        if (IsAnyModifierReleased(hk)) return true;
    }
    // Extract main key from hk.name
    std::string mainKey = hk.name;
    size_t plusPos = mainKey.rfind('+');
    if (plusPos != std::string::npos && plusPos + 1 < mainKey.size()) {
        mainKey = mainKey.substr(plusPos + 1);
    }
    return (unsigned int)kb->vkCode == KeyNameToVirtualKey(mainKey);
}

static LRESULT CALLBACK LowLevelMouseProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    
     
     if (nCode >= 0 && g_HotkeyCapturing.load()) {
         MSLLHOOKSTRUCT* ms = (MSLLHOOKSTRUCT*)lParam;
         Hotkey* ct = g_CapturingHotkey.load();
         if (!ct) { g_HotkeyCapturing.store(false); return 1; }
         if (ct == &g_Config.globalToggleHotkey) {
             if (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN || wParam == WM_MBUTTONDOWN ||
                 wParam == WM_XBUTTONDOWN || wParam == WM_MOUSEWHEEL) {
                 return 1;
             }
         }
         std::string name;
         if (wParam == WM_LBUTTONDOWN) name = "LButton";
         else if (wParam == WM_RBUTTONDOWN) name = "RButton";
         else if (wParam == WM_MBUTTONDOWN) name = "MButton";
         else if (wParam == WM_XBUTTONDOWN) {
             int btn = GET_XBUTTON_WPARAM(ms->mouseData);
             name = (btn == XBUTTON1) ? "XButton1" : "XButton2";
         }
         else if (wParam == WM_MOUSEWHEEL) {
             int delta = GET_WHEEL_DELTA_WPARAM(wParam);
             name = (delta > 0) ? "WheelUp" : "WheelDown";
         }
         else return CallNextHookEx(g_MouseHook, nCode, wParam, lParam);
         Hotkey phk = ParseHotkey(name);
         std::string cf = GetHotkeyConflictName(phk);
         if (!cf.empty() && ct != &g_Config.globalToggleHotkey) {
             g_DialogMsg = cf; g_DialogCapTarget = ct; g_PendingHotkey = phk;
             g_ShowDialog = DIALOG_HOTKEY_CONFLICT;
         } else {
             *ct = phk;
             MarkConfigDirty();
         }
         g_HotkeyCapturing.store(false);
         g_CapturingHotkey.store(nullptr);
         return 1;
     }

     if (nCode >= 0 && !g_HotkeyCapturing.load()) {
        MSLLHOOKSTRUCT* ms = (MSLLHOOKSTRUCT*)lParam;

        if (g_Recording && !(ms->flags & LLMHF_INJECTED)) {
            bool valid = true;
            RecordedEvent ev;
            ev.timestamp = timeGetTime() - g_RecordStartTime;
            ev.x = ms->pt.x;
            ev.y = ms->pt.y;
            ev.wheelDelta = 0;
            ev.vkCode = 0;

            if (wParam == WM_LBUTTONDOWN)      { ev.type = RecordedEvent::MouseDown; ev.mouseFlags = MOUSEEVENTF_LEFTDOWN; }
            else if (wParam == WM_LBUTTONUP)    { ev.type = RecordedEvent::MouseUp;   ev.mouseFlags = MOUSEEVENTF_LEFTUP; }
            else if (wParam == WM_RBUTTONDOWN)  { ev.type = RecordedEvent::MouseDown; ev.mouseFlags = MOUSEEVENTF_RIGHTDOWN; }
            else if (wParam == WM_RBUTTONUP)    { ev.type = RecordedEvent::MouseUp;   ev.mouseFlags = MOUSEEVENTF_RIGHTUP; }
            else if (wParam == WM_MBUTTONDOWN)  { ev.type = RecordedEvent::MouseDown; ev.mouseFlags = MOUSEEVENTF_MIDDLEDOWN; }
            else if (wParam == WM_MBUTTONUP)    { ev.type = RecordedEvent::MouseUp;   ev.mouseFlags = MOUSEEVENTF_MIDDLEUP; }
            else if (wParam == WM_XBUTTONDOWN)  { ev.type = RecordedEvent::MouseDown; ev.mouseFlags = (HIWORD(ms->mouseData) == XBUTTON1) ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XDOWN; ev.vkCode = HIWORD(ms->mouseData); }
            else if (wParam == WM_XBUTTONUP)    { ev.type = RecordedEvent::MouseUp;   ev.mouseFlags = (HIWORD(ms->mouseData) == XBUTTON1) ? MOUSEEVENTF_XUP : MOUSEEVENTF_XUP; ev.vkCode = HIWORD(ms->mouseData); }
            else if (wParam == WM_MOUSEWHEEL)   { ev.type = RecordedEvent::Wheel; ev.wheelDelta = (SHORT)HIWORD(ms->mouseData); }
            else if (wParam == WM_MOUSEMOVE)    { ev.type = RecordedEvent::Move; }
            else { valid = false; }

            if (valid) {
                if (ev.type == RecordedEvent::Move) {
                    if (g_RecordedEvents.empty() || g_RecordedEvents.back().type != RecordedEvent::Move) {
                        g_RecordedEvents.push_back(ev);
                    } else {
                        DWORD dt = ev.timestamp - g_RecordedEvents.back().timestamp;
                        if (dt >= 50) {
                            g_RecordedEvents.push_back(ev);
                        } else {
                            g_RecordedEvents.back() = ev;
                        }
                    }
                } else {
                    g_RecordedEvents.push_back(ev);
                }
            }
        }

        if (ms->flags & LLMHF_INJECTED) {
            return CallNextHookEx(g_MouseHook, nCode, wParam, lParam);
        }

        if (nCode >= 0 && g_HotkeyCapturing.load()) {
            Hotkey* ct = g_CapturingHotkey.load();
            if (!ct) { g_HotkeyCapturing.store(false); return 0; }
            if (ct == &g_Config.globalToggleHotkey) {
                return 1;
            }
            std::string name;
            if (wParam == WM_LBUTTONDOWN) name = "LButton";
            else if (wParam == WM_RBUTTONDOWN) name = "RButton";
            else if (wParam == WM_MBUTTONDOWN) name = "MButton";
            else if (wParam == WM_XBUTTONDOWN) {
                int btn = GET_XBUTTON_WPARAM(ms->mouseData);
                name = (btn == XBUTTON1) ? "XButton1" : "XButton2";
            }
            else if (wParam == WM_MOUSEWHEEL) {
                int delta = GET_WHEEL_DELTA_WPARAM(ms->mouseData);
                name = (delta > 0) ? "WheelUp" : "WheelDown";
            }
            else return 0;
            Hotkey phk = ParseHotkey(name);
            std::string cf = GetHotkeyConflictName(phk);
            if (!cf.empty()) {
                g_DialogMsg = cf; g_DialogCapTarget = ct; g_PendingHotkey = phk;
                g_ShowDialog = DIALOG_HOTKEY_CONFLICT;
            } else {
                *ct = phk;
                SaveConfig(g_Config);
            }
            g_CapturedModifiers.clear();
            g_HotkeyCapturing.store(false);
            g_CapturingHotkey.store(nullptr);
            return 1;
        }

        if (wParam == WM_LBUTTONDOWN && g_IgnoreNextLButtonDown.exchange(false)) {
            return CallNextHookEx(g_MouseHook, nCode, wParam, lParam);
        }
        if (wParam == WM_LBUTTONUP && g_IgnoreNextLButtonUp.exchange(false)) {
            return CallNextHookEx(g_MouseHook, nCode, wParam, lParam);
        }

        // 热键捕获模式下不触发任何功能（必须在所有热键检查之前）
        if (g_HotkeyCapturing.load())
            return CallNextHookEx(g_MouseHook, nCode, wParam, lParam);

        if (IsHotkeyMouseDown(g_Config.globalToggleHotkey, wParam, ms) ||
            IsHotkeyMouseUp(g_Config.globalToggleHotkey, wParam, ms)) {
            if (IsHotkeyMouseDown(g_Config.globalToggleHotkey, wParam, ms)) {
                if (!g_GlobalToggleKeyDown.exchange(true)) {
                    g_Config.globalEnabled = !g_Config.globalEnabled;
                    g_GlobalEnabledAtomic.store(g_Config.globalEnabled);
                    if (!g_Config.globalEnabled) StopAllScripts();
                    g_PendingGlobalToggle.store(g_Config.globalEnabled ? 1 : 0);
                    g_PendingConfigSave.store(true);
                    g_ConfigDirtyTick.store(GetTickCount());
                }
            }
            if (IsHotkeyMouseUp(g_Config.globalToggleHotkey, wParam, ms)) {
                g_GlobalToggleKeyDown.store(false);
            }
            return 0;
        }

        if (!g_GlobalEnabledAtomic.load()) return CallNextHookEx(g_MouseHook, nCode, wParam, lParam);

        if (g_Config.launch.enabled) {
            if (IsHotkeyMouseDown(g_Config.launch.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.launch]() { HandleLaunchDown(cfg); }); return 0; }
            if (IsHotkeyMouseUp(g_Config.launch.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.launch]() { HandleLaunchUp(cfg); }); return 0; }
            // Launch按住期间按了右键，标记跳过本次数字键切换
            if (g_launchDown.load() && wParam == WM_RBUTTONDOWN)
                { g_rButtonDuringLaunch.store(true); }
        }
        if (g_Config.throwCfg.enabled) {
            if (IsHotkeyMouseDown(g_Config.throwCfg.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.throwCfg]() { HandleThrowDown(cfg); }); return 0; }
            if (IsHotkeyMouseUp(g_Config.throwCfg.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.throwCfg]() { HandleThrowUp(cfg); }); return 0; }
        }
        if (g_Config.mount.enabled) {
            if (IsHotkeyMouseDown(g_Config.mount.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.mount]() { HandleMount(cfg); }); return 0; }
            if (IsHotkeyWheel(g_Config.mount.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.mount]() { HandleMount(cfg); }); return 0; }
        }
        if (g_Config.mount2.enabled) {
            if (IsHotkeyMouseDown(g_Config.mount2.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.mount2]() { HandleMount(cfg); }); return 0; }
            if (IsHotkeyWheel(g_Config.mount2.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.mount2]() { HandleMount(cfg); }); return 0; }
        }
        if (g_Config.recall.enabled) {
            if (IsHotkeyMouseDown(g_Config.recall.hotkey, wParam, ms))
                { RunAsync([cfg = g_Config.recall]() { HandleRecall(cfg); }); return 0; }
        }
        if (g_Config.autoCapture.enabled) {
            if (IsHotkeyMouseDown(g_Config.autoCapture.hotkey, wParam, ms)) {
                bool starting = !s_AutoCaptureRunning.load();
                g_PendingFeatureNotifyName = "自动捕捉"; g_PendingFeatureNotifyState = starting; g_PendingFeatureNotify.store(true);
                if (starting) HandleAutoCapture(g_Config.autoCapture);
                else StopAutoCapture();
                return 0;
            }
        }
        if (g_Config.autoClearBox.enabled) {
            if (IsHotkeyMouseDown(g_Config.autoClearBox.hotkey, wParam, ms)) {
                bool starting = !s_AutoClearBoxRunning.load();
                g_PendingFeatureNotifyName = "自动清童话绿球"; g_PendingFeatureNotifyState = starting; g_PendingFeatureNotify.store(true);
                if (starting) HandleAutoClearBox(g_Config.autoClearBox);
                else StopAutoClearBox();
                return 0;
            }
        }
        if (g_Config.autoRunMap.enabled) {
            if (IsHotkeyMouseDown(g_Config.autoRunMap.hotkey, wParam, ms)) {
                bool starting = !g_AutoRunMapRunning.load();
                g_PendingFeatureNotifyName = "自动跑图"; g_PendingFeatureNotifyState = starting; g_PendingFeatureNotify.store(true);
                if (starting) HandleAutoRunMap(g_Config.autoRunMap);
                else StopAutoRunMap();
                return 0;
            }
        }
        for (size_t i = 0; i < g_Config.scripts.size(); i++) {
            const auto& sc = g_Config.scripts[i];
            if (sc.active && sc.hotkey.type == Hotkey::Mouse) {
                if (IsHotkeyMouseDown(sc.hotkey, wParam, ms))
                    { g_PendingFeatureNotifyName = sc.displayName; g_PendingFeatureNotifyState = true; g_PendingFeatureNotify.store(true); RunAsync([sc]() { HandleScriptTrigger(sc); }); return 0; }
                if (IsHotkeyMouseUp(sc.hotkey, wParam, ms))
                    { g_PendingFeatureNotifyName = sc.displayName; g_PendingFeatureNotifyState = false; g_PendingFeatureNotify.store(true); HandleScriptKeyUp(sc); return 0; }
            }
        }
    }
    return CallNextHookEx(g_MouseHook, nCode, wParam, lParam);
}

static LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam)
 {
     if (nCode >= 0 && g_HotkeyCapturing.load()) {
         KBDLLHOOKSTRUCT* kb = (KBDLLHOOKSTRUCT*)lParam;
         if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
             int vk = (int)kb->vkCode;
             Hotkey* ct = g_CapturingHotkey.load();
             if (!ct) { g_HotkeyCapturing.store(false); return 1; }
             if (vk == VK_ESCAPE) {
                 *ct = Hotkey();
                 g_CapturedModifiers.clear();
                 g_HotkeyCapturing.store(false);
                 g_CapturingHotkey.store(nullptr);
                 return 1;
             }
             if (vk == VK_CONTROL || vk == VK_LCONTROL ||
                 vk == VK_MENU || vk == VK_LMENU ||
                 vk == VK_SHIFT || vk == VK_LSHIFT ||
                 vk == VK_LWIN) return 1;
             char buf[32] = {};
             // Right modifiers: capture as standalone hotkey
             if (vk == VK_RCONTROL) snprintf(buf, sizeof(buf), "RCtrl");
             else if (vk == VK_RMENU) snprintf(buf, sizeof(buf), "RAlt");
             else if (vk == VK_RSHIFT) snprintf(buf, sizeof(buf), "RShift");
             else if (vk == VK_RWIN) snprintf(buf, sizeof(buf), "RWin");
             // NumEnter: extended flag distinguishes from main Enter
             else if (vk == VK_RETURN && (kb->flags & LLKHF_EXTENDED)) snprintf(buf, sizeof(buf), "NumEnter");
             else if (vk >= VK_F1 && vk <= VK_F24) snprintf(buf, sizeof(buf), "F%d", vk - VK_F1 + 1);
             else if (vk >= '0' && vk <= '9') snprintf(buf, sizeof(buf), "%c", (char)vk);
             else if (vk >= 'A' && vk <= 'Z') snprintf(buf, sizeof(buf), "%c", (char)vk);
             else if (vk == VK_TAB) snprintf(buf, sizeof(buf), "Tab");
             else if (vk == VK_SPACE) snprintf(buf, sizeof(buf), "Space");
             else if (vk == VK_RETURN) snprintf(buf, sizeof(buf), "Enter");
             else if (vk == VK_BACK) snprintf(buf, sizeof(buf), "Backspace");
             else if (vk == VK_UP) snprintf(buf, sizeof(buf), "Up");
             else if (vk == VK_DOWN) snprintf(buf, sizeof(buf), "Down");
             else if (vk == VK_LEFT) snprintf(buf, sizeof(buf), "Left");
             else if (vk == VK_RIGHT) snprintf(buf, sizeof(buf), "Right");
             else if (vk == VK_DELETE) snprintf(buf, sizeof(buf), "Delete");
             else if (vk == VK_INSERT) snprintf(buf, sizeof(buf), "Insert");
             else if (vk == VK_HOME) snprintf(buf, sizeof(buf), "Home");
             else if (vk == VK_END) snprintf(buf, sizeof(buf), "End");
             else if (vk == VK_PRIOR) snprintf(buf, sizeof(buf), "PgUp");
             else if (vk == VK_NEXT) snprintf(buf, sizeof(buf), "PgDn");
             else if (vk == VK_CAPITAL) snprintf(buf, sizeof(buf), "CapsLock");
             else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) snprintf(buf, sizeof(buf), "Num%d", vk - VK_NUMPAD0);
             else if (vk == VK_MULTIPLY) snprintf(buf, sizeof(buf), "Num*");
             else if (vk == VK_ADD) snprintf(buf, sizeof(buf), "Num+");
             else if (vk == VK_SUBTRACT) snprintf(buf, sizeof(buf), "Num-");
             else if (vk == VK_DECIMAL) snprintf(buf, sizeof(buf), "Num.");
             else if (vk == VK_DIVIDE) snprintf(buf, sizeof(buf), "Num/");
             else if (vk == VK_NUMLOCK) snprintf(buf, sizeof(buf), "NumLock");
             else if (vk == VK_SNAPSHOT) snprintf(buf, sizeof(buf), "PrintScreen");
             else if (vk == VK_SCROLL) snprintf(buf, sizeof(buf), "ScrollLock");
             else if (vk == VK_PAUSE) snprintf(buf, sizeof(buf), "Pause");
             else if (vk == VK_APPS) snprintf(buf, sizeof(buf), "Apps");
             else if (vk == VK_OEM_3)  snprintf(buf, sizeof(buf), "`");
             else if (vk == VK_OEM_MINUS) snprintf(buf, sizeof(buf), "-");
             else if (vk == VK_OEM_PLUS) snprintf(buf, sizeof(buf), "=");
             else if (vk == VK_OEM_4)  snprintf(buf, sizeof(buf), "[");
             else if (vk == VK_OEM_6)  snprintf(buf, sizeof(buf), "]");
             else if (vk == VK_OEM_5)  snprintf(buf, sizeof(buf), "\\");
             else if (vk == VK_OEM_1)  snprintf(buf, sizeof(buf), ";");
             else if (vk == VK_OEM_7)  snprintf(buf, sizeof(buf), "'");
             else if (vk == VK_OEM_COMMA) snprintf(buf, sizeof(buf), ",");
             else if (vk == VK_OEM_PERIOD) snprintf(buf, sizeof(buf), ".");
             else if (vk == VK_OEM_2)  snprintf(buf, sizeof(buf), "/");
            else {
                UINT ch = MapVirtualKeyA(vk, MAPVK_VK_TO_CHAR);
                if ((ch & 0x7FFF) >= ' ') {
                    snprintf(buf, sizeof(buf), "%c", (char)(ch & 0x7F));
                } else {
                    UINT sc = (kb->scanCode & 0xFF);
                    LONG lKey = (sc << 16) | (1 << 25);
                    wchar_t wbuf[64] = {};
                    if (GetKeyNameTextW(lKey, wbuf, 64) > 0) {
                        WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, buf, sizeof(buf), nullptr, nullptr);
                    } else {
                        snprintf(buf, sizeof(buf), "Key%d", vk);
                    }
                }
            }
             std::string s = buf;
             Hotkey phk = ParseHotkey(s);
             std::string cf = GetHotkeyConflictName(phk);
             if (!cf.empty() && ct != &g_Config.globalToggleHotkey) {
                 g_DialogMsg = cf; g_DialogCapTarget = ct; g_PendingHotkey = phk;
                 g_ShowDialog = DIALOG_HOTKEY_CONFLICT;
             } else {
                 *ct = phk;
                 SaveConfig(g_Config);
             }
             g_CapturedModifiers.clear();
             g_HotkeyCapturing.store(false);
             g_CapturingHotkey.store(nullptr);
             return 1;
         }
         return 1;
     }

     if (nCode >= 0 && !g_HotkeyCapturing.load()) {
         KBDLLHOOKSTRUCT* kb = (KBDLLHOOKSTRUCT*)lParam;

         if (g_Recording && !(kb->flags & LLKHF_INJECTED) && kb->vkCode != VK_F12) {
             if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
                 RecordedEvent ev;
                 ev.type = RecordedEvent::KeyDown;
                 ev.timestamp = timeGetTime() - g_RecordStartTime;
                 ev.vkCode = kb->vkCode;
                 ev.mouseFlags = 0;
                 ev.wheelDelta = 0;
                 ev.x = 0;
                 ev.y = 0;
                 g_RecordedEvents.push_back(ev);
             } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
                 RecordedEvent ev;
                 ev.type = RecordedEvent::KeyUp;
                 ev.timestamp = timeGetTime() - g_RecordStartTime;
                 ev.vkCode = kb->vkCode;
                 ev.mouseFlags = 0;
                 ev.wheelDelta = 0;
                 ev.x = 0;
                 ev.y = 0;
                 g_RecordedEvents.push_back(ev);
             }
         }

         // F12 停止录制
         if (g_Recording && wParam == WM_KEYDOWN && kb->vkCode == VK_F12) {
             g_Recording = false;
             HookBridge::notifyF12Pressed();
             return 0;
         }

         // 热键捕获模式下不触发任何功能（必须在所有热键检查之前）
         if (g_HotkeyCapturing.load())
             return CallNextHookEx(g_KeyboardHook, nCode, wParam, lParam);

         // 脚本发送的按键不触发热键（防止脚本按键触发其他脚本）
         // 使用时间窗口检测，因为STM32发送的是真实USB HID事件
         if (IsScriptSendingInput())
             return CallNextHookEx(g_KeyboardHook, nCode, wParam, lParam);

         if (IsHotkeyKeyDown(g_Config.globalToggleHotkey, wParam, kb)) {
             if (!g_GlobalToggleKeyDown.exchange(true)) {
                 g_Config.globalEnabled = !g_Config.globalEnabled;
                 g_GlobalEnabledAtomic.store(g_Config.globalEnabled);
                 if (!g_Config.globalEnabled) StopAllScripts();
                 g_PendingGlobalToggle.store(g_Config.globalEnabled ? 1 : 0);
                 g_PendingConfigSave.store(true);
                 g_ConfigDirtyTick.store(GetTickCount());
             }
             return 0;
         }
         if (IsHotkeyKeyUp(g_Config.globalToggleHotkey, wParam, kb)) {
             g_GlobalToggleKeyDown.store(false);
             return 0;
         }

         // F10 切换悬浮窗显示/隐藏（不受全局开关限制，录制时不响应）
         if (!g_Recording && wParam == WM_KEYDOWN && kb->vkCode == VK_F10) {
             HookBridge::notifyF10Pressed();
             return 0;
         }

         // 悬浮窗锁定/解锁（使用配置的热键，默认F11）
         if (g_Config.overlayLockHotkey.type != Hotkey::None) {
             if (IsHotkeyKeyDown(g_Config.overlayLockHotkey, wParam, kb)) {
                 HookBridge::notifyF11Pressed();
                 return 0;
             }
         }

         if (!g_GlobalEnabledAtomic.load()) return CallNextHookEx(g_KeyboardHook, nCode, wParam, lParam);

         if (g_Config.launch.enabled) {
             if (IsHotkeyKeyDown(g_Config.launch.hotkey, wParam, kb))
                 { RunAsync([cfg = g_Config.launch]() { HandleLaunchDown(cfg); }); return 0; }
             if (IsHotkeyKeyUp(g_Config.launch.hotkey, wParam, kb))
                 { RunAsync([cfg = g_Config.launch]() { HandleLaunchUp(cfg); }); return 0; }
         }
         if (g_Config.throwCfg.enabled) {
             if (IsHotkeyKeyDown(g_Config.throwCfg.hotkey, wParam, kb))
                 { RunAsync([cfg = g_Config.throwCfg]() { HandleThrowDown(cfg); }); return 0; }
             if (IsHotkeyKeyUp(g_Config.throwCfg.hotkey, wParam, kb))
                 { RunAsync([cfg = g_Config.throwCfg]() { HandleThrowUp(cfg); }); return 0; }
         }
         if (g_Config.mount.enabled) {
             if (IsHotkeyKeyDown(g_Config.mount.hotkey, wParam, kb))
                 { RunAsync([cfg = g_Config.mount]() { HandleMount(cfg); }); return 0; }
         }
         if (g_Config.mount2.enabled) {
             if (IsHotkeyKeyDown(g_Config.mount2.hotkey, wParam, kb))
                 { RunAsync([cfg = g_Config.mount2]() { HandleMount(cfg); }); return 0; }
         }
         if (g_Config.recall.enabled) {
             if (IsHotkeyKeyDown(g_Config.recall.hotkey, wParam, kb))
                 { RunAsync([cfg = g_Config.recall]() { HandleRecall(cfg); }); return 0; }
         }
         if (g_Config.autoCapture.enabled) {
             if (IsHotkeyKeyDown(g_Config.autoCapture.hotkey, wParam, kb)) {
                 bool starting = !s_AutoCaptureRunning.load();
                 g_PendingFeatureNotifyName = "自动捕捉"; g_PendingFeatureNotifyState = starting; g_PendingFeatureNotify.store(true);
                 if (starting) HandleAutoCapture(g_Config.autoCapture);
                 else StopAutoCapture();
                 return 0;
             }
         }
         if (g_Config.autoClearBox.enabled) {
             if (IsHotkeyKeyDown(g_Config.autoClearBox.hotkey, wParam, kb)) {
                 bool starting = !s_AutoClearBoxRunning.load();
                 g_PendingFeatureNotifyName = "自动清童话绿球"; g_PendingFeatureNotifyState = starting; g_PendingFeatureNotify.store(true);
                 if (starting) HandleAutoClearBox(g_Config.autoClearBox);
                 else StopAutoClearBox();
                 return 0;
             }
         }
         if (g_Config.autoRunMap.enabled) {
             if (IsHotkeyKeyDown(g_Config.autoRunMap.hotkey, wParam, kb)) {
                 bool starting = !g_AutoRunMapRunning.load();
                 g_PendingFeatureNotifyName = "自动跑图"; g_PendingFeatureNotifyState = starting; g_PendingFeatureNotify.store(true);
                 if (starting) HandleAutoRunMap(g_Config.autoRunMap);
                 else StopAutoRunMap();
                 return 0;
             }
         }
         for (size_t i = 0; i < g_Config.scripts.size(); i++) {
             const auto& sc = g_Config.scripts[i];
             if (sc.active && sc.hotkey.type == Hotkey::Keyboard) {
                 if (IsHotkeyKeyDown(sc.hotkey, wParam, kb))
                     { g_PendingFeatureNotifyName = sc.displayName; g_PendingFeatureNotifyState = true; g_PendingFeatureNotify.store(true); RunAsync([sc]() { HandleScriptTrigger(sc); }); return 0; }
                 if (IsHotkeyKeyUp(sc.hotkey, wParam, kb))
                     { g_PendingFeatureNotifyName = sc.displayName; g_PendingFeatureNotifyState = false; g_PendingFeatureNotify.store(true); HandleScriptKeyUp(sc); return 0; }
             }
         }

         if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
             if (g_Config.launch.enabled && !g_Config.launch.loopKeys.empty()) {
                 for (size_t i = 0; i < g_Config.launch.loopKeys.size(); i++) {
                     const std::string& lk = g_Config.launch.loopKeys[i];
                     unsigned int vk = KeyNameToVirtualKey(lk);
                     if (vk && (unsigned int)kb->vkCode == vk) {
                         SyncLaunchKey(lk);
                         int nextIdx = (int)i + 2;
                         if (nextIdx > (int)g_Config.launch.loopKeys.size()) nextIdx = 1;
                         g_pressCount.store(nextIdx);
                         break;
                     }
                 }
             }
         }
     }
     return CallNextHookEx(g_KeyboardHook, nCode, wParam, lParam);
 }

void InstallHooks()
{
    g_MouseHook = SetWindowsHookExA(WH_MOUSE_LL, LowLevelMouseProc, GetModuleHandleA(nullptr), 0);
    g_KeyboardHook = SetWindowsHookExA(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandleA(nullptr), 0);
}

void UninstallHooks()
{
    if (g_MouseHook) { UnhookWindowsHookEx(g_MouseHook); g_MouseHook = nullptr; }
    if (g_KeyboardHook) { UnhookWindowsHookEx(g_KeyboardHook); g_KeyboardHook = nullptr; }
}
