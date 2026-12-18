#include "globals.h"
#include <algorithm>

// 筛选位定义: bit0=键盘 bit1=左键 bit2=右键 bit3=移动 bit4=滚轮 bit5=延时
static bool filterEnabled(int bit) { return (g_RecordFilterFlags >> bit) & 1; }

// 鼠标事件是否匹配当前筛选
static bool mouseFilterCheck(unsigned long flags) {
    if (flags == MOUSEEVENTF_LEFTDOWN || flags == MOUSEEVENTF_LEFTUP)
        return filterEnabled(1);  // 左键
    if (flags == MOUSEEVENTF_RIGHTDOWN || flags == MOUSEEVENTF_RIGHTUP)
        return filterEnabled(2);  // 右键
    return true;  // 中键/其他，默认通过
}

std::vector<ScriptAction> ConvertRecordedEvents(const std::vector<RecordedEvent>& events) {
    std::vector<ScriptAction> actions;
    DWORD prevTime = 0;

    for (size_t i = 0; i < events.size(); i++) {
        const auto& ev = events[i];

        // 延时筛选 (bit5)
        if (filterEnabled(5) && ev.timestamp > prevTime && i > 0) {
            int delayMs = (int)(ev.timestamp - prevTime);
            if (delayMs > 0) {
                ScriptAction da;
                da.type = "delay";
                da.delay = delayMs;
                actions.push_back(da);
            }
        }
        prevTime = ev.timestamp;

        // 键盘事件 (bit0)
        if (ev.type == RecordedEvent::KeyDown && filterEnabled(0)) {
            if (ev.vkCode == VK_LCONTROL || ev.vkCode == VK_RCONTROL ||
                ev.vkCode == VK_LSHIFT || ev.vkCode == VK_RSHIFT ||
                ev.vkCode == VK_LMENU || ev.vkCode == VK_RMENU ||
                ev.vkCode == VK_LWIN || ev.vkCode == VK_RWIN) {
                ScriptAction a;
                a.type = "keyDown";
                a.key = VirtualKeyToKeyName(ev.vkCode);
                actions.push_back(a);
            } else {
                bool hasUp = false;
                DWORD upTime = 0;
                for (size_t j = i + 1; j < events.size(); j++) {
                    if (events[j].type == RecordedEvent::KeyUp && events[j].vkCode == ev.vkCode) {
                        hasUp = true;
                        upTime = events[j].timestamp;
                        break;
                    }
                    if (events[j].type == RecordedEvent::KeyDown && events[j].vkCode == ev.vkCode)
                        break;
                }
                ScriptAction a;
                a.key = VirtualKeyToKeyName(ev.vkCode);
                if (hasUp) {
                    int hold = (int)(upTime - ev.timestamp);
                    a.type = "keyTap";
                    a.holdMs = (hold > 0 && hold < 5000) ? hold : 40;
                } else {
                    a.type = "keyDown";
                }
                actions.push_back(a);
            }
        } else if (ev.type == RecordedEvent::KeyUp && filterEnabled(0)) {
            if (ev.vkCode == VK_LCONTROL || ev.vkCode == VK_RCONTROL ||
                ev.vkCode == VK_LSHIFT || ev.vkCode == VK_RSHIFT ||
                ev.vkCode == VK_LMENU || ev.vkCode == VK_RMENU ||
                ev.vkCode == VK_LWIN || ev.vkCode == VK_RWIN) {
                ScriptAction a;
                a.type = "keyUp";
                a.key = VirtualKeyToKeyName(ev.vkCode);
                actions.push_back(a);
            } else {
                bool matchedDown = false;
                for (size_t j = 0; j < i; j++) {
                    if (events[j].type == RecordedEvent::KeyDown && events[j].vkCode == ev.vkCode) {
                        bool used = false;
                        for (size_t k = j + 1; k < i; k++) {
                            if (events[k].type == RecordedEvent::KeyUp && events[k].vkCode == ev.vkCode) {
                                used = true;
                                break;
                            }
                        }
                        if (!used) { matchedDown = true; break; }
                    }
                }
                if (!matchedDown) {
                    ScriptAction a;
                    a.type = "keyUp";
                    a.key = VirtualKeyToKeyName(ev.vkCode);
                    actions.push_back(a);
                }
            }
        } else if (ev.type == RecordedEvent::MouseDown && mouseFilterCheck(ev.mouseFlags)) {
            ScriptAction a;
            a.type = "mouseDown";
            a.mouseFlags = ev.mouseFlags;
            if (ev.mouseFlags == MOUSEEVENTF_XDOWN) a.mouseData = (int)ev.vkCode;
            actions.push_back(a);
        } else if (ev.type == RecordedEvent::MouseUp && mouseFilterCheck(ev.mouseFlags)) {
            bool matchedDown = false;
            for (size_t j = 0; j < i; j++) {
                if (events[j].type == RecordedEvent::MouseDown && events[j].mouseFlags == ev.mouseFlags) {
                    bool used = false;
                    for (size_t k = j + 1; k < i; k++) {
                        if (events[k].type == RecordedEvent::MouseUp && events[k].mouseFlags == ev.mouseFlags) {
                            used = true;
                            break;
                        }
                    }
                    if (!used) { matchedDown = true; break; }
                }
            }
            if (matchedDown) {
                ScriptAction a;
                a.type = "mouseClick";
                a.mouseFlags = ev.mouseFlags;
                if (ev.mouseFlags == MOUSEEVENTF_XDOWN) a.mouseData = (int)ev.vkCode;
                a.holdMs = 40;
                actions.push_back(a);
            } else {
                ScriptAction a;
                a.type = "mouseUp";
                a.mouseFlags = ev.mouseFlags;
                if (ev.mouseFlags == MOUSEEVENTF_XUP) a.mouseData = (int)ev.vkCode;
                actions.push_back(a);
            }
        } else if (ev.type == RecordedEvent::Wheel && filterEnabled(4)) {
            ScriptAction a;
            a.type = "mouseWheel";
            a.wheelDelta = ev.wheelDelta;
            actions.push_back(a);
        } else if (ev.type == RecordedEvent::Move && filterEnabled(3)) {
            ScriptAction a;
            a.type = "mouseMoveTo";
            a.x = std::to_string(ev.x);
            a.y = std::to_string(ev.y);
            a.moveMode = 1;
            actions.push_back(a);
        }
    }

    return actions;
}

std::vector<RecordedEvent> GetRecordedEvents() {
    return g_RecordedEvents;
}
