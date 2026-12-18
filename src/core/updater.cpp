#include "globals.h"

// The public source snapshot has no update server. Builds without an update
// backend stay offline; replace these functions if you add your own feed.
void CheckForUpdate()
{
    g_UpdateAvailable = false;
    g_UpdateDownloading = false;
    g_UpdateStatus = "源码版未启用在线更新，请从源码仓库获取新版本。";
}

void DownloadUpdate()
{
    g_UpdateAvailable = false;
    g_UpdateDownloading = false;
    g_UpdateStatus = "源码版未启用在线更新，请从源码仓库获取新版本。";
}

void ApplyUpdate()
{
}

bool ValidateConfig()
{
    auto checkDelay = [](int v) -> bool { return v >= 0 && v <= 10000; };
    auto checkRange = [](int v) -> bool { return v >= 0 && v <= 500; };

    if (!checkDelay(g_Config.launch.delay1)) return false;
    if (!checkDelay(g_Config.launch.delay2)) return false;
    if (!checkDelay(g_Config.launch.releaseDelay)) return false;
    if (!checkRange(g_Config.launch.randRange)) return false;

    if (!checkDelay(g_Config.throwCfg.delay1)) return false;
    if (!checkDelay(g_Config.throwCfg.delay2)) return false;
    if (!checkDelay(g_Config.throwCfg.delay3)) return false;
    if (!checkDelay(g_Config.throwCfg.delay4)) return false;
    if (!checkRange(g_Config.throwCfg.randRange)) return false;
    if (!checkDelay(g_Config.throwCfg.delayBeforeClick)) return false;

    if (!checkDelay(g_Config.mount.delay1)) return false;
    if (!checkDelay(g_Config.mount.delay2)) return false;
    if (!checkDelay(g_Config.mount.delay3)) return false;
    if (!checkRange(g_Config.mount.randRange)) return false;

    if (!checkDelay(g_Config.recall.delay1)) return false;
    if (!checkDelay(g_Config.recall.delay2)) return false;
    if (!checkDelay(g_Config.recall.delay3)) return false;
    if (!checkDelay(g_Config.recall.delay4)) return false;
    if (!checkDelay(g_Config.recall.delay5)) return false;
    if (!checkDelay(g_Config.recall.delay6)) return false;
    if (!checkDelay(g_Config.recall.delay7)) return false;
    if (!checkDelay(g_Config.recall.delay8)) return false;
    if (!checkRange(g_Config.recall.randRange)) return false;

    return true;
}
