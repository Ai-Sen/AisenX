#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>
#include <atomic>
#include <chrono>

#include "auto_run_map.h"
#include "sift_tracker.h"
#include "input_sim.h"
#include "config.h"

// ============================================================
// 全局状态
// ============================================================

std::atomic<bool> g_AutoRunMapRunning{false};
AutoRunMapStatus g_AutoRunMapStatus;

// ============================================================
// RouteManager - JSON 解析
// ============================================================

bool RouteManager::loadFromFile(const std::string& jsonPath) {
    std::string content = ReadFileContent(jsonPath);
    if (content.empty()) return false;

    m_allPoints.clear();
    m_markTypeNames.clear();

    // 解析 JSON 数组: [{"markType":701, "point":{"lat":-881,"lng":-635}, "markTypeName":"黑晶琉璃", ...}, ...]
    // 使用已有的 ParseJsonInt/ParseJsonString 逐对象解析
    size_t pos = content.find('[');
    if (pos == std::string::npos) return false;
    pos++;

    int depth = 1;
    size_t objStart = std::string::npos;
    bool inQuote = false, escape = false;

    while (pos < content.size() && depth > 0) {
        char c = content[pos];
        if (escape) { escape = false; }
        else if (c == '\\') { escape = true; }
        else if (c == '"') { inQuote = !inQuote; }
        else if (!inQuote) {
            if (c == '{') {
                if (depth == 1) objStart = pos;
                depth++;
            } else if (c == '}') {
                depth--;
                if (depth == 1 && objStart != std::string::npos) {
                    std::string obj = content.substr(objStart, pos - objStart + 1);

                    Waypoint wp;
                    wp.markType = ParseJsonInt(obj, "markType", 0);
                    wp.name = ParseJsonString(obj, "markTypeName");

                    // 解析嵌套 point 对象
                    size_t pointPos = obj.find("\"point\"");
                    if (pointPos != std::string::npos) {
                        size_t braceStart = obj.find('{', pointPos);
                        size_t braceEnd = obj.find('}', braceStart);
                        if (braceStart != std::string::npos && braceEnd != std::string::npos) {
                            std::string pointObj = obj.substr(braceStart, braceEnd - braceStart + 1);
                            int lat = ParseJsonInt(pointObj, "lat", 0);
                            int lng = ParseJsonInt(pointObj, "lng", 0);
                            wp.mapX = tileToPixelX((float)lng);
                            wp.mapY = tileToPixelY((float)lat);
                        }
                    }

                    if (wp.markType > 0) {
                        m_allPoints.push_back(wp);
                        if (!wp.name.empty()) {
                            m_markTypeNames[wp.markType] = wp.name;
                        }
                    }
                    objStart = std::string::npos;
                }
            } else if (c == '[') {
                depth++;
            } else if (c == ']') {
                depth--;
            }
        }
        pos++;
    }

    return !m_allPoints.empty();
}

std::vector<std::pair<int, std::string>> RouteManager::getMarkTypes() const {
    std::vector<std::pair<int, std::string>> result;
    // 统计每个 markType 的点数
    std::map<int, int> counts;
    for (const auto& wp : m_allPoints) {
        counts[wp.markType]++;
    }
    for (const auto& [type, count] : counts) {
        std::string name;
        auto it = m_markTypeNames.find(type);
        if (it != m_markTypeNames.end()) {
            name = it->second;
        } else {
            name = "类型" + std::to_string(type);
        }
        name += " (" + std::to_string(count) + "点)";
        result.emplace_back(type, name);
    }
    return result;
}

Route RouteManager::getRoute(int markType) const {
    Route route;
    route.markType = markType;
    auto it = m_markTypeNames.find(markType);
    if (it != m_markTypeNames.end()) route.name = it->second;
    else route.name = "类型" + std::to_string(markType);

    for (const auto& wp : m_allPoints) {
        if (wp.markType == markType) {
            route.waypoints.push_back(wp);
        }
    }
    return route;
}

std::vector<Route> RouteManager::getAllRoutes() const {
    std::map<int, Route> routeMap;
    for (const auto& wp : m_allPoints) {
        if (routeMap.find(wp.markType) == routeMap.end()) {
            routeMap[wp.markType].markType = wp.markType;
            auto it = m_markTypeNames.find(wp.markType);
            if (it != m_markTypeNames.end())
                routeMap[wp.markType].name = it->second;
            else
                routeMap[wp.markType].name = "类型" + std::to_string(wp.markType);
        }
        routeMap[wp.markType].waypoints.push_back(wp);
    }
    std::vector<Route> routes;
    for (auto& [_, r] : routeMap) routes.push_back(std::move(r));
    return routes;
}

// ============================================================
// Navigator - 方向计算与 WASD 输入
// ============================================================

float Navigator::computeAngleDeg(float dx, float dy) {
    // 注意: 大图 Y 轴向下, 屏幕 Y 轴也向下
    // dx>0=右, dy>0=下 (大图坐标)
    // 屏幕上: 右=D, 上=W(屏幕Y减小), 左=A, 下=S(屏幕Y增大)
    // 假设大图坐标与屏幕方向一致 (Y向下)
    // 角度: 0=右, 90=上 (屏幕), -90=下
    // atan2 参数: atan2(-dy, dx) 使 Y 向上为正
    return std::atan2(-dy, dx) * 180.0f / 3.14159265f;
}

std::vector<std::string> Navigator::angleToKeys(float angleDeg) {
    std::vector<std::string> keys;

    // 8 方向映射
    // 角度定义: 0=右, 90=上, 180/-180=左, -90=下
    if (angleDeg >= -22.5f && angleDeg < 22.5f) {
        keys.push_back("D");
    } else if (angleDeg >= 22.5f && angleDeg < 67.5f) {
        keys.push_back("D");
        keys.push_back("W");
    } else if (angleDeg >= 67.5f && angleDeg < 112.5f) {
        keys.push_back("W");
    } else if (angleDeg >= 112.5f && angleDeg < 157.5f) {
        keys.push_back("A");
        keys.push_back("W");
    } else if (angleDeg >= 157.5f || angleDeg < -157.5f) {
        keys.push_back("A");
    } else if (angleDeg >= -157.5f && angleDeg < -112.5f) {
        keys.push_back("A");
        keys.push_back("S");
    } else if (angleDeg >= -112.5f && angleDeg < -67.5f) {
        keys.push_back("S");
    } else if (angleDeg >= -67.5f && angleDeg < -22.5f) {
        keys.push_back("D");
        keys.push_back("S");
    }

    return keys;
}

void Navigator::pressKeys(const std::vector<std::string>& keys) {
    for (const auto& key : keys) {
        SendKeyName(key, true);
    }
}

void Navigator::releaseKeys(const std::vector<std::string>& keys) {
    for (const auto& key : keys) {
        SendKeyName(key, false);
    }
}

void Navigator::setTarget(float targetX, float targetY) {
    m_targetX = targetX;
    m_targetY = targetY;
}

float Navigator::getDistance(float currentX, float currentY) const {
    float dx = m_targetX - currentX;
    float dy = m_targetY - currentY;
    return std::sqrt(dx * dx + dy * dy);
}

bool Navigator::isReached(float currentX, float currentY, float radius) const {
    return getDistance(currentX, currentY) <= radius;
}

bool Navigator::update(float currentX, float currentY) {
    float dx = m_targetX - currentX;
    float dy = m_targetY - currentY;
    float dist = std::sqrt(dx * dx + dy * dy);

    // 太近则停止
    if (dist < 5.0f) {
        releaseKeys(m_activeKeys);
        m_activeKeys.clear();
        return false;
    }

    // 计算方向
    float angle = computeAngleDeg(dx, dy);
    auto newKeys = angleToKeys(angle);

    // 按键变化时先释放旧键
    if (newKeys != m_activeKeys) {
        releaseKeys(m_activeKeys);
        m_activeKeys = newKeys;
        pressKeys(m_activeKeys);
    }

    return true;
}

void Navigator::stop() {
    releaseKeys(m_activeKeys);
    m_activeKeys.clear();
}

// ============================================================
// 主循环
// ============================================================

void HandleAutoRunMap(const AutoRunMapConfig& cfg) {
    if (g_AutoRunMapRunning.load()) return;
    g_AutoRunMapRunning = true;

    // 在新线程中运行
    std::thread([cfg]() {
        // 初始化状态
        {
            AutoRunMapStatus st;
            st.running = true;
            g_AutoRunMapStatus = st;
        }

        // 初始化 SIFT 追踪器
        SiftTracker tracker;
        tracker.setSiftNFeatures(cfg.siftNFeatures);
        tracker.setMatchRatio(cfg.matchRatio);
        tracker.setMinMatchCount(cfg.minMatchCount);
        tracker.setRansacThreshold(cfg.ransacThreshold);
        tracker.setLocalSearchRadius(cfg.localSearchRadius);
        tracker.setForceRelocAfterLost(cfg.forceRelocAfterLost);
        tracker.setClaheLimit(cfg.claheLimit);
        tracker.setQueryMaxEdge(cfg.queryMaxEdge);

        // 解析路径 (相对于 exe 目录)
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir = exePath;
        size_t pos = exeDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);

        auto toFull = [&exeDir](const std::string& rel) -> std::string {
            int wlen = MultiByteToWideChar(CP_UTF8, 0, rel.c_str(), -1, nullptr, 0);
            std::wstring wrel(wlen - 1, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, rel.c_str(), -1, &wrel[0], wlen);
            std::wstring full = exeDir + wrel;
            int mlen = WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string result(mlen - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, &result[0], mlen, nullptr, nullptr);
            return result;
        };

        std::string mapPath = toFull(cfg.logicMapPath);
        std::string anchorsPath = toFull(cfg.anchorsPath);

        if (!tracker.init(mapPath, anchorsPath, cfg.mapNFeatures)) {
            g_AutoRunMapStatus.running = false;
            g_AutoRunMapRunning = false;
            return;
        }

        // 加载路线
        RouteManager routeMgr;
        std::string routePath = toFull(cfg.routeJsonPath);
        if (!routeMgr.loadFromFile(routePath)) {
            g_AutoRunMapStatus.running = false;
            g_AutoRunMapRunning = false;
            return;
        }

        // 获取路线
        Route route;
        if (cfg.selectedMarkType == 0) {
            // 使用第一个可用路线
            auto routes = routeMgr.getAllRoutes();
            if (routes.empty()) {
                g_AutoRunMapStatus.running = false;
                g_AutoRunMapRunning = false;
                return;
            }
            route = routes[0];
        } else {
            route = routeMgr.getRoute(cfg.selectedMarkType);
        }

        if (route.waypoints.empty()) {
            g_AutoRunMapStatus.running = false;
            g_AutoRunMapRunning = false;
            return;
        }

        // 导航
        Navigator nav;
        int waypointIdx = 0;
        nav.setTarget(route.waypoints[0].mapX, route.waypoints[0].mapY);

        auto lastMoveTime = std::chrono::steady_clock::now();

        while (g_AutoRunMapRunning.load()) {
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - lastMoveTime).count();

            if (elapsed >= cfg.moveIntervalMs) {
                lastMoveTime = now;

                // SIFT 追踪
                SiftTrackResult trackResult;
                tracker.trackFrame(cfg.minimapX, cfg.minimapY,
                                   cfg.minimapW, cfg.minimapH, trackResult);

                // 更新全局状态
                g_AutoRunMapStatus.tracking = trackResult.tracked;
                g_AutoRunMapStatus.inertial = trackResult.inertial;
                g_AutoRunMapStatus.currentX = trackResult.mapX;
                g_AutoRunMapStatus.currentY = trackResult.mapY;
                g_AutoRunMapStatus.lostFrames = tracker.getLostFrames();

                if (trackResult.tracked && !trackResult.inertial) {
                    // 检查是否到达当前 waypoint
                    if (nav.isReached(trackResult.mapX, trackResult.mapY,
                                      (float)cfg.waypointReachRadius)) {
                        waypointIdx++;
                        if (waypointIdx >= (int)route.waypoints.size()) {
                            if (cfg.loopRoute) {
                                waypointIdx = 0;
                            } else {
                                break; // 路线完成
                            }
                        }
                        auto& wp = route.waypoints[waypointIdx];
                        nav.setTarget(wp.mapX, wp.mapY);
                    }

                    // 导航移动
                    nav.update(trackResult.mapX, trackResult.mapY);
                } else {
                    // 追踪丢失时暂停移动
                    nav.stop();
                }

                // 更新状态
                g_AutoRunMapStatus.currentWaypointIdx = waypointIdx;
                g_AutoRunMapStatus.totalWaypoints = (int)route.waypoints.size();
                if (waypointIdx < (int)route.waypoints.size()) {
                    g_AutoRunMapStatus.waypointName = route.waypoints[waypointIdx].name;
                    g_AutoRunMapStatus.distanceToTarget =
                        nav.getDistance(trackResult.mapX, trackResult.mapY);
                }
            }

            Sleep(1); // 避免忙等待
        }

        // 停止
        nav.stop();
        g_AutoRunMapStatus.running = false;
        g_AutoRunMapRunning = false;
    }).detach();
}

void StopAutoRunMap() {
    g_AutoRunMapRunning = false;
}
