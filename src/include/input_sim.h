#pragma once
#include <string>
#include <cstdint>
#include "config.h"

void InputInit();
void InputShutdown();
void InputSetSTM32Mode(bool enable);
const char* InputGetModeName();
const char* InputGetLastUsedModeName();
void SendKeyName(const std::string& key, bool down);
void SendKeyTap(const std::string& key, int holdMs = 0);
void SendDigitScancodeTap(const std::string& key, int holdMs);
void SendScan(unsigned int scanCode, bool down);
void SendVirtualKey(unsigned int vkCode, bool down);
void SendMouse(unsigned long flags, unsigned long mouseData = 0);
void SendMouseWheel(int delta);
void SendMouseMoveTo(int x, int y);
void SendMouseMoveToJitter(int x, int y, int amplitude = 2);
void SendMouseSmoothMove(int x, int y, int durationMs = 50, bool jitter = false);
void SendMouseMoveRel(int dx, int dy);

unsigned int KeyNameToScanCode(const std::string& name);
unsigned int KeyNameToVirtualKey(const std::string& name);
Hotkey ParseHotkey(const std::string& name);
int RandomRange(int base, int range);
