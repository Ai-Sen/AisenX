#pragma once
#include <string>
#include <vector>
#include <map>
#include <atomic>

#include "config.h"

// ============================================================
// 路线点
// ============================================================

struct Waypoint {
    float mapX;        // 大图像素坐标 X
    float mapY;        // 大图像素坐标 Y
    int markType;      // 标点类型 (701=黑晶琉璃等)
    std::string name;  // 名称
};

// ============================================================
// 路线 (按 markType 分组)
// ============================================================

struct Route {
    int markType = 0;
    std::string name;                // 路线名 (markType 名)
    std::vector<Waypoint> waypoints;
};

// ============================================================
// 路线管理器
// ============================================================

class RouteManager {
public:
    // 从 JSON 文件加载所有标点
    bool loadFromFile(const std::string& jsonPath);

    // 获取所有可用 markType 列表 (markType, 中文名)
    std::vector<std::pair<int, std::string>> getMarkTypes() const;

    // 获取指定 markType 的路线
    Route getRoute(int markType) const;

    // 获取所有路线
    std::vector<Route> getAllRoutes() const;

    // 是否已加载
    bool isLoaded() const { return !m_allPoints.empty(); }
    int getTotalPoints() const { return (int)m_allPoints.size(); }

private:
    std::vector<Waypoint> m_allPoints;
    std::map<int, std::string> m_markTypeNames; // markType -> 中文名

    // 坐标转换: 游戏 tile 坐标 → 大图像素坐标
    // pixel_x = lng + 3072, pixel_y = lat + 2816
    static float tileToPixelX(float lng) { return lng + 3072.0f; }
    static float tileToPixelY(float lat) { return lat + 2816.0f; }
};

// ============================================================
// 导航引擎
// ============================================================

class Navigator {
public:
    // 设置当前目标
    void setTarget(float targetX, float targetY);

    // 根据当前位置计算方向并发送 WASD 按键
    // 返回 true 表示正在移动
    bool update(float currentX, float currentY);

    // 检查是否到达目标
    bool isReached(float currentX, float currentY, float radius) const;

    // 停止移动 (释放所有按键)
    void stop();

    // 获取当前目标
    float getTargetX() const { return m_targetX; }
    float getTargetY() const { return m_targetY; }

    // 获取距离目标的距离 (像素)
    float getDistance(float currentX, float currentY) const;

private:
    float m_targetX = 0, m_targetY = 0;
    std::vector<std::string> m_activeKeys;

    // 计算角度 (-180~180, 0=右, 90=上)
    static float computeAngleDeg(float dx, float dy);

    // 角度映射为 WASD 方向键
    std::vector<std::string> angleToKeys(float angleDeg);

    // 发送按键
    void pressKeys(const std::vector<std::string>& keys);
    void releaseKeys(const std::vector<std::string>& keys);
};

// ============================================================
// 自动跑图状态 (供 UI 查询)
// ============================================================

struct AutoRunMapStatus {
    bool running = false;
    bool tracking = false;          // SIFT 定位中
    bool inertial = false;          // 惯性保持
    float currentX = 0, currentY = 0; // 当前地图坐标
    int currentWaypointIdx = 0;     // 当前目标 waypoint 序号
    int totalWaypoints = 0;         // 总 waypoint 数
    std::string waypointName;       // 当前 waypoint 名
    float distanceToTarget = 0;     // 距目标距离
    int lostFrames = 0;             // 连续丢失帧数
};

// 全局状态 (线程安全, 供 UI 读取)
extern std::atomic<bool> g_AutoRunMapRunning;
extern AutoRunMapStatus g_AutoRunMapStatus;

// 启动/停止自动跑图
void HandleAutoRunMap(const AutoRunMapConfig& cfg);
void StopAutoRunMap();
