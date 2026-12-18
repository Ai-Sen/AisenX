#pragma once
#include <opencv2/core.hpp>
#include <vector>
#include <string>
#include <functional>

// ============================================================
// 自动采矿引擎 — YOLO检测 + 瞄准收敛 + 采集状态机
// 移植自 GameAuto automator.py:walk_to_mine()
//
// 功能: 检测矿石→瞄准→靠近→长按采集→下一目标
// 附带: 野怪闪避、障碍物闪避、盲挖、扫描模式
// ============================================================

struct OreDetection {
    cv::Rect bbox;
    cv::Point2f center;
    float confidence = 0;
    float area = 0;
};

class MiningEngine {
public:
    MiningEngine();
    ~MiningEngine();

    // 启动/停止
    void start();
    void stop();
    void pause();
    void resume();
    bool isRunning() const { return m_running; }
    bool isPaused() const { return m_paused; }
    bool isMining() const { return m_state == MineState::Mining || m_state == MineState::Waiting; }

    // 主循环 (每帧调用)
    // frame: 全屏截图 BGR
    // 返回 true = 正在采矿/闪避 (调用者应暂停导航)
    bool tick(const cv::Mat& frame);

    // 获取检测结果 (用于UI显示)
    const std::vector<OreDetection>& getLastDetections() const { return m_lastOres; }

    // 统计
    int getMineCount() const { return m_mineCount; }
    int getDetectionCount() const { return m_detectCount; }

    // YOLO 模型已加载?
    void setModelLoaded(bool loaded) { m_modelLoaded = loaded; }

    // 配置参数
    struct Config {
        float confidence = 0.3f;
        int mineHoldMs = 2000;        // 长按采集时间
        int mineWaitMs = 6000;        // 采集后等待
        int maxPerRoute = 5;          // 单次路线最大采集数
        float turnScale = 0.65f;
        float turnDecay = 150.0f;
        float turnCap = 120.0f;
        float fastTurnFactor = 0.60f;
        float fastTurnCap = 130.0f;
        int lockedMatchMaxDist = 350;
        int creatureDodgePx = 400;
        int creatureCooldownFrames = 15;
        int obstacleDodgePx = 500;
        int obstacleCooldownFrames = 10;
        float creatureDetectRatio = 0.3f;  // 中心30%检测野怪
        float obstacleDetectRatio = 0.2f;  // 中心20%检测障碍
        float distFarRatio = 0.03f;
        float distCloseRatio = 0.10f;
        float growthNeeded = 1.10f;
        int aimAlignWindow = 50;      // dx < 此值触发采集
        int deadZone = 5;             // 转向死区
    };

    void setConfig(const Config& cfg) { m_cfg = cfg; }
    const Config& getConfig() const { return m_cfg; }

    // 日志回调
    std::function<void(const std::string&)> onLog;

    // 鼠标/键盘操作回调 (由调用者注入, 使用 STM32 HID 或 SendInput)
    std::function<void(int dx, int dy)> onMouseMoveRelative;
    std::function<void()> onMouseDown;
    std::function<void()> onMouseUp;
    std::function<void(const std::string& key)> onKeyDown;
    std::function<void(const std::string& key)> onKeyUp;
    std::function<void(int ms)> onSleep;  // 毫秒级等待

private:
    // 状态机
    enum class MineState {
        Idle,
        Searching,    // 搜索矿石
        Approaching,  // 靠近矿石
        Aiming,       // 精确瞄准
        Mining,       // 长按采集
        Waiting,      // 采集后等待冷却
        Dodging       // 闪避野怪/障碍
    };

    // 核心算法
    OreDetection findBestTarget(const std::vector<OreDetection>& ores, int screenCX, int screenCY);
    OreDetection matchLocked(const std::vector<OreDetection>& ores, const cv::Point2f& lockedPos);
    void calcTurn(float dx, float dy, float& outDx, float& outDy);
    void fastTurn(float dx, float dy, float& outDx, float& outDy);
    float estimateDistanceRatio(const OreDetection& ore, int screenH);

    // 动作
    void doAim(const OreDetection& target, int screenCX, int screenCY);
    void doMine();
    void doDodge(float direction, int cooldown);

    // 状态
    MineState m_state = MineState::Idle;
    bool m_running = false;
    bool m_paused = false;

    // 目标跟踪
    OreDetection m_lockedTarget;
    bool m_hasTarget = false;
    float m_smoothedArea = 0;
    float m_initialArea = 0;
    int m_lostCount = 0;
    int m_maxLost = 20;

    // 闪避
    int m_avoidCooldown = 0;
    bool m_forceStop = false;

    // 定时器
    int m_mineTimer = 0;
    unsigned long long m_waitEndTime = 0;  // 等待结束的绝对时间(ms)
    int m_dodgeTimer = 0;

    // 统计
    int m_mineCount = 0;
    int m_detectCount = 0;
    int m_routeMineCount = 0;

    // 上次采集时间
    unsigned long long m_lastMineTime = 0;

    // 上次检测结果
    std::vector<OreDetection> m_lastOres;

    // 模型状态
    bool m_modelLoaded = false;

    // 配置
    Config m_cfg;

    // 辅助
    unsigned long long currentTimeMs();
};
