#pragma once
#include <windows.h>
#include <string>

bool STM32_Open(const char* portName);
void STM32_Close();
void STM32_CloseAll();
bool STM32_IsOpen();
bool STM32_AutoConnect();
std::string STM32_FindComPortByVidPid();
void STM32_PollConnection();
bool STM32_HealthCheck();

bool STM32_HID_Open();
void STM32_HID_Close();
bool STM32_HID_IsOpen();
bool STM32_HID_SendReport(uint8_t reportId, const uint8_t* data, uint8_t len);

bool STM32_KeyboardDown(unsigned int virtualKey);
bool STM32_KeyboardUp(unsigned int virtualKey);
bool STM32_KeyboardDownScan(unsigned int scanCode);
bool STM32_KeyboardUpScan(unsigned int scanCode);
bool STM32_MouseDown(unsigned long flags);
bool STM32_MouseUp(unsigned long flags);
bool STM32_MouseWheel(int delta);
bool STM32_MouseMove(int x, int y);
void STM32_Delay(int ms);
void STM32_Reset();

void STM32_SendRaw(const char* cmd);
bool STM32_SendCmdChecked(const char* cmd);

bool STM32_EnterBootloader();
bool STM32_FlashFirmware(const wchar_t* firmwarePath);
