#pragma once
#include <string>
#include <vector>
#include <atomic>
#include <functional>
#include <opencv2/core.hpp>

struct ExecWaypoint {
    float x = 0;
    float y = 0;
    std::string name;
    std::string action = "walk";
};

enum class ExecState { Idle, Running, Paused, Finished, Error };

struct ExecStatus {
    ExecState state = ExecState::Idle;
    int currentIdx = 0;
    int totalWaypoints = 0;
    float currentX = 0;
    float currentY = 0;
    float targetX = 0;
    float targetY = 0;
    float distanceToTarget = 0;
    float angleToTarget = 0;
    std::string currentWpName;
    int lap = 0;
    float heading = -1;
    bool inBattle = false;
    bool isMining = false;
    bool isStuck = false;
};

class MinimapDetector;
class ArrowTracker;
class LoFtrPositioner;
class MapPositionTracker;
class MiningEngine;

class RouteExecutor {
public:
    RouteExecutor();
    ~RouteExecutor();

    void setRoute(const std::vector<ExecWaypoint>& waypoints);
    void setLoop(bool loop) { m_loop = loop; }
    void setReachRadius(float radius) { m_reachRadius = radius; }
    void setMoveInterval(int ms) { m_moveIntervalMs = ms; }
    void setMouseRotation(bool enabled) { m_mouseRotation = enabled; }

    void setMinimapDetector(MinimapDetector* det) { m_minimapDetector = det; }
    void setArrowTracker(ArrowTracker* arrow) { m_arrow = arrow; }
    void setLoftrPositioner(LoFtrPositioner* loftr) { m_loftr = loftr; }
    void setOrbTracker(MapPositionTracker* tracker) { m_orbTracker = tracker; }
    void setMiningEngine(MiningEngine* mining) { m_mining = mining; }

    void enableBattleEscape(bool en) { m_enableBattleEscape = en; }
    void enableStuckRecovery(bool en) { m_enableStuckRecovery = en; }
    void enableWaypointSkip(bool en) { m_enableWaypointSkip = en; }
    void enableMining(bool en) { m_enableMining = en; }
    void enableArrowHeading(bool en) { m_enableArrowHeading = en; }

    void setEscapePositions(const std::vector<cv::Point>& positions);
    void setBattleWaitMs(int ms) { m_battleWaitMs = ms; }
    void setStuckThreshold(int frames) { m_stuckThreshold = frames; }

    void start();
    void pause();
    void resume();
    void stop();

    void updatePosition(float x, float y);
    ExecStatus getStatus() const;
    bool isRunning() const { return m_state == ExecState::Running || m_state == ExecState::Paused; }

    void tick(const cv::Mat& screenBGR);

    std::function<void(const std::string&)> onLog;
    std::function<void(int dx, int dy)> onMouseMoveRelative;
    std::function<void()> onMouseDown;
    std::function<void()> onMouseUp;
    std::function<void(const std::string& key)> onKeyDown;
    std::function<void(const std::string& key)> onKeyUp;
    std::function<void(int ms)> onSleep;

private:
    void navigateToTarget();
    void releaseAllKeys();
    void pressKeys(const std::vector<std::string>& keys);
    void releaseKeys(const std::vector<std::string>& keys);
    std::vector<std::string> angleToKeys(float angleDeg);
    float computeAngleDeg(float dx, float dy) const;
    float distance(float x1, float y1, float x2, float y2) const;
    void sendKeyDown(const std::string& key);
    void sendKeyUp(const std::string& key);

    void escapeBattle();
    bool detectBattle(const cv::Mat& screenBGR);
    void recoverFromStuck();
    int checkWaypointSkip();
    void navigateByArrow();
    bool doPosition(const cv::Mat& screenBGR);

    std::vector<ExecWaypoint> m_waypoints;
    bool m_loop = true;
    float m_reachRadius = 30.0f;
    int m_moveIntervalMs = 50;
    bool m_mouseRotation = false;

    ExecState m_state = ExecState::Idle;
    int m_currentIdx = 0;
    int m_lap = 0;
    float m_currentX = 0;
    float m_currentY = 0;
    bool m_hasPosition = false;
    std::vector<std::string> m_activeKeys;

    MinimapDetector* m_minimapDetector = nullptr;
    ArrowTracker* m_arrow = nullptr;
    LoFtrPositioner* m_loftr = nullptr;
    MapPositionTracker* m_orbTracker = nullptr;
    MiningEngine* m_mining = nullptr;

    bool m_enableBattleEscape = true;
    bool m_enableStuckRecovery = true;
    bool m_enableWaypointSkip = true;
    bool m_enableMining = false;
    bool m_enableArrowHeading = true;

    bool m_inBattle = false;
    unsigned long long m_lastBattleTime = 0;
    int m_battleWaitMs = 9000;
    std::vector<cv::Point> m_escapePositions;
    cv::Rect m_calibratedMinimapRegion;

    float m_prevPosX = 0, m_prevPosY = 0;
    int m_stuckCount = 0;
    int m_stuckThreshold = 20;
    int m_skipLookahead = 5;
    float m_currentHeading = -1;
    bool m_useLoftr = true;
};
