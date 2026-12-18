#pragma once
#include "config.h"
#include <atomic>
#include <functional>

extern std::atomic<bool> g_launchDown;
extern std::atomic<bool> g_throwDown;
extern std::atomic<int> g_pressCount;
extern std::atomic<bool> g_exiting;
extern std::atomic<bool> g_rButtonDuringLaunch;
extern std::string g_lastLaunchKey;

void RunAsync(std::function<void()> fn);
void HandleLaunchDown(const LaunchConfig& cfg);
void HandleLaunchUp(const LaunchConfig& cfg);
void HandleThrowDown(const ThrowConfig& cfg);
void HandleThrowUp(const ThrowConfig& cfg);
void HandleMount(const MountConfig& cfg);
void HandleRecall(const RecallConfig& cfg);
void SyncLaunchKey(const std::string& key);
