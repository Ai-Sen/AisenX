#include "route_executor.h"
#include "minimap_detector.h"
#include "arrow_tracker.h"
#include "loftr_positioner.h"
#include "map_position_tracker.h"
#include "mining_engine.h"
#include "globals.h"
#include <cmath>
#include <algorithm>
#include <windows.h>
#include <random>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

RouteExecutor::RouteExecutor() = default;
RouteExecutor::~RouteExecutor() { stop(); }

void RouteExecutor::setRoute(const std::vector<ExecWaypoint>& waypoints)
{
    m_waypoints = waypoints;
    m_currentIdx = 0;
    m_lap = 0;
}

void RouteExecutor::setEscapePositions(const std::vector<cv::Point>& positions)
{
    m_escapePositions = positions;
    if (m_escapePositions.empty()) {
        int screenW = GetSystemMetrics(SM_CXSCREEN);
        int screenH = GetSystemMetrics(SM_CYSCREEN);
        float sx = screenW / 1920.0f;
        float sy = screenH / 1080.0f;
        m_escapePositions = {
            {static_cast<int>(1114 * sx), static_cast<int>(883 * sy)},
            {static_cast<int>(960 * sx),  static_cast<int>(540 * sy)},
            {static_cast<int>(700 * sx),  static_cast<int>(540 * sy)},
            {static_cast<int>(960 * sx),  static_cast<int>(400 * sy)},
            {static_cast<int>(600 * sx),  static_cast<int>(540 * sy)},
        };
    }
}

void RouteExecutor::start()
{
    if (m_waypoints.empty()) {
        if (onLog) onLog("路线为空，无法启动");
        return;
    }
    m_currentIdx = 0;
    m_lap = 0;
    m_state = ExecState::Running;
    m_hasPosition = false;
    m_stuckCount = 0;
    m_inBattle = false;
    if (onLog) onLog("开始执行路线 (" + std::to_string(m_waypoints.size()) + "个航点)");
}

void RouteExecutor::pause()
{
    if (m_state == ExecState::Running) {
        m_state = ExecState::Paused;
        releaseAllKeys();
        if (onLog) onLog("已暂停");
    }
}

void RouteExecutor::resume()
{
    if (m_state == ExecState::Paused) {
        m_state = ExecState::Running;
        if (onLog) onLog("已恢复");
    }
}

void RouteExecutor::stop()
{
    releaseAllKeys();
    m_state = ExecState::Idle;
    if (m_mining) m_mining->stop();
    if (onLog) onLog("已停止");
}

void RouteExecutor::updatePosition(float x, float y)
{
    m_currentX = x;
    m_currentY = y;
    m_hasPosition = true;
}

ExecStatus RouteExecutor::getStatus() const
{
    ExecStatus s;
    s.state = m_state;
    s.currentIdx = m_currentIdx;
    s.totalWaypoints = (int)m_waypoints.size();
    s.currentX = m_currentX;
    s.currentY = m_currentY;
    s.lap = m_lap;
    s.heading = m_currentHeading;
    s.inBattle = m_inBattle;
    s.isMining = m_mining ? m_mining->isMining() : false;
    s.isStuck = m_stuckCount > m_stuckThreshold / 2;

    if (!m_waypoints.empty() && m_currentIdx < (int)m_waypoints.size()) {
        const auto& wp = m_waypoints[m_currentIdx];
        s.targetX = wp.x;
        s.targetY = wp.y;
        s.currentWpName = wp.name;
        s.distanceToTarget = distance(m_currentX, m_currentY, wp.x, wp.y);
        float dx = wp.x - m_currentX;
        float dy = wp.y - m_currentY;
        s.angleToTarget = computeAngleDeg(dx, dy);
    }
    return s;
}

bool RouteExecutor::doPosition(const cv::Mat& screenBGR)
{
    cv::Mat minimap;
    if (m_minimapDetector) {
        cv::Rect region = m_minimapDetector->detect(screenBGR);
        if (region.width > 0) {
            minimap = screenBGR(region);
            m_calibratedMinimapRegion = region;
        }
    }
    if (minimap.empty()) return false;

    if (m_useLoftr && m_loftr && m_loftr->isLoaded() && m_loftr->hasPosition()) {
        float x, y;
        int inliers;
        if (m_loftr->match(minimap, x, y, inliers)) {
            updatePosition(x, y);
            return true;
        }
    }
    if (m_orbTracker && m_orbTracker->isLoaded()) {
        cv::Mat bgr;
        if (minimap.channels() == 4) cv::cvtColor(minimap, bgr, cv::COLOR_BGRA2BGR);
        else bgr = minimap;
        auto pos = m_orbTracker->match(bgr, m_currentX, m_currentY);
        if (pos.found) {
            updatePosition(pos.x, pos.y);
            return true;
        }
    }
    return false;
}

bool RouteExecutor::detectBattle(const cv::Mat& screenBGR)
{
    if (!m_enableBattleEscape || !m_minimapDetector) return false;
    m_minimapDetector->reset();
    cv::Rect newRegion = m_minimapDetector->detect(screenBGR);
    if (newRegion.width <= 0) return true;
    if (m_calibratedMinimapRegion.width > 0) {
        int dx = std::abs(newRegion.x - m_calibratedMinimapRegion.x);
        int dy = std::abs(newRegion.y - m_calibratedMinimapRegion.y);
        if (dx > m_calibratedMinimapRegion.width * 0.5 ||
            dy > m_calibratedMinimapRegion.height * 0.5) return true;
    }
    return false;
}

void RouteExecutor::escapeBattle()
{
    if (onLog) onLog("进入战斗，退出中...");
    releaseAllKeys();
    if (m_mining) m_mining->stop();

    if (onSleep) onSleep(m_battleWaitMs);
    else Sleep(m_battleWaitMs);

    sendKeyDown("Esc");
    Sleep(50);
    sendKeyUp("Esc");
    Sleep(1500);

    for (const auto& pos : m_escapePositions) {
        if (onMouseMoveRelative) {
            int screenCX = GetSystemMetrics(SM_CXSCREEN) / 2;
            int screenCY = GetSystemMetrics(SM_CYSCREEN) / 2;
            onMouseMoveRelative(pos.x - screenCX, pos.y - screenCY);
        }
        Sleep(50);
        if (onMouseDown) onMouseDown();
        Sleep(50);
        if (onMouseUp) onMouseUp();
        Sleep(150);
    }

    if (onLog) onLog("逃跑完成");

    if (m_currentIdx < (int)m_waypoints.size() - 1) {
        m_currentIdx++;
        if (onLog) onLog("战斗后前往 [" + std::to_string(m_currentIdx) + "] " + m_waypoints[m_currentIdx].name);
    }

    m_inBattle = false;
    m_lastBattleTime = GetTickCount64();
}

void RouteExecutor::recoverFromStuck()
{
    if (onLog) onLog("卡住了！自救 (" + std::to_string(m_stuckCount) + "帧)");
    releaseAllKeys();

    if (m_arrow && m_hasPosition && m_currentIdx < (int)m_waypoints.size()) {
        const auto& wp = m_waypoints[m_currentIdx];
        float dx = wp.x - m_currentX;
        float dy = wp.y - m_currentY;
        float desired = std::atan2(dx, -dy) * 180.0f / M_PI;
        if (desired < 0) desired += 360;
        if (m_currentHeading >= 0) {
            float correction = desired - m_currentHeading;
            if (correction > 180) correction -= 360;
            if (correction < -180) correction += 360;
            int turn = static_cast<int>(correction * 12.0f);
            turn = std::max(-400, std::min(400, turn));
            if (onMouseMoveRelative) onMouseMoveRelative(turn, 0);
            if (onSleep) onSleep(300);
        }
    } else {
        std::random_device rd;
        std::mt19937 gen(rd());
        int turn = 200 + gen() % 180;
        if (gen() % 2 == 0) turn = -turn;
        if (onMouseMoveRelative) onMouseMoveRelative(turn, 0);
        if (onSleep) onSleep(300);
    }

    sendKeyDown("W");
    Sleep(500);
    sendKeyUp("W");

    if (m_loftr && m_loftr->isLoaded() && m_hasPosition) {
        m_loftr->initPosition(m_currentX, m_currentY);
    }
    m_stuckCount = 0;
}

int RouteExecutor::checkWaypointSkip()
{
    if (!m_enableWaypointSkip || !m_hasPosition) return m_currentIdx;
    if (m_currentIdx >= (int)m_waypoints.size()) return m_currentIdx;
    float currentDist = distance(m_currentX, m_currentY,
                                  m_waypoints[m_currentIdx].x, m_waypoints[m_currentIdx].y);
    if (currentDist <= 150) return m_currentIdx;
    int bestIdx = m_currentIdx;
    float bestDist = currentDist;
    int end = std::min(m_currentIdx + m_skipLookahead, (int)m_waypoints.size());
    for (int i = m_currentIdx + 1; i < end; i++) {
        float d = distance(m_currentX, m_currentY, m_waypoints[i].x, m_waypoints[i].y);
        if (d < bestDist && d < currentDist * 0.8f) {
            bestDist = d;
            bestIdx = i;
        }
    }
    return bestIdx;
}

void RouteExecutor::navigateByArrow()
{
    if (!m_arrow || m_currentHeading < 0) return;
    if (m_currentIdx >= (int)m_waypoints.size()) return;
    const auto& wp = m_waypoints[m_currentIdx];
    float dx = wp.x - m_currentX;
    float dy = wp.y - m_currentY;
    float desired = std::atan2(dx, -dy) * 180.0f / M_PI;
    if (desired < 0) desired += 360;
    float correction = desired - m_currentHeading;
    if (correction > 180) correction -= 360;
    if (correction < -180) correction += 360;
    if (std::abs(correction) > 5) {
        int turn = static_cast<int>(correction * 6.0f);
        turn = std::max(-200, std::min(200, turn));
        if (onMouseMoveRelative) onMouseMoveRelative(turn, 0);
    }
}

void RouteExecutor::tick(const cv::Mat& screenBGR)
{
    if (m_state != ExecState::Running) return;
    if (m_waypoints.empty()) return;

    if (m_currentIdx >= (int)m_waypoints.size()) {
        if (m_loop) {
            m_currentIdx = 0;
            m_lap++;
            if (onLog) onLog("开始第 " + std::to_string(m_lap + 1) + " 圈");
        } else {
            m_state = ExecState::Finished;
            releaseAllKeys();
            if (onLog) onLog("路线执行完成！");
            return;
        }
    }

    if (!screenBGR.empty()) {
        doPosition(screenBGR);
        if (m_enableArrowHeading && m_arrow) {
            cv::Mat minimap;
            if (m_minimapDetector) {
                cv::Rect region = m_minimapDetector->getCachedRegion();
                if (region.width > 0) minimap = screenBGR(region);
            }
            if (!minimap.empty()) {
                m_currentHeading = m_arrow->detectHeading(minimap);
            }
        }
    }

    if (!m_hasPosition) return;

    if (m_enableBattleEscape && !screenBGR.empty()) {
        unsigned long long now = GetTickCount64();
        if (now - m_lastBattleTime > 8000) {
            if (detectBattle(screenBGR)) {
                m_inBattle = true;
                escapeBattle();
                return;
            }
        }
    }

    if (m_enableStuckRecovery) {
        float posDiff = std::hypot(m_currentX - m_prevPosX, m_currentY - m_prevPosY);
        if (posDiff < 2.0f) m_stuckCount++;
        else m_stuckCount = 0;
        if (m_stuckCount > m_stuckThreshold) {
            recoverFromStuck();
            m_prevPosX = m_currentX;
            m_prevPosY = m_currentY;
            return;
        }
    }

    int newIdx = checkWaypointSkip();
    if (newIdx != m_currentIdx) {
        if (onLog) onLog("纠正路线 → [" + std::to_string(newIdx) + "] " + m_waypoints[newIdx].name);
        m_currentIdx = newIdx;
    }

    if (m_enableMining && m_mining && m_mining->isRunning() && !screenBGR.empty()) {
        if (m_mining->tick(screenBGR)) {
            releaseAllKeys();
            return;
        }
    }

    const auto& wp = m_waypoints[m_currentIdx];
    float dist = distance(m_currentX, m_currentY, wp.x, wp.y);

    if (dist <= std::max(m_reachRadius, 40.0f)) {
        if (onLog) onLog("到达 " + wp.name + " (" + std::to_string((int)wp.x) + "," + std::to_string((int)wp.y) + ")");
        releaseAllKeys();
        if (wp.action == "wait") {
            if (onSleep) onSleep(1000);
            else Sleep(1000);
        }
        m_currentIdx++;
        m_stuckCount = 0;
        return;
    }

    if (m_hasPosition) {
        float dx = wp.x - m_currentX;
        float dy = wp.y - m_currentY;
        float angle = computeAngleDeg(dx, dy);
        float prevDx = wp.x - m_prevPosX;
        float prevDy = wp.y - m_prevPosY;
        if (std::hypot(m_currentX - m_prevPosX, m_currentY - m_prevPosY) > 2) {
            float actualAngle = computeAngleDeg(m_currentX - m_prevPosX, m_currentY - m_prevPosY);
            float correction = angle - actualAngle;
            if (correction > 180) correction -= 360;
            if (correction < -180) correction += 360;
            if (std::abs(correction) > 2) {
                int turn = static_cast<int>(correction * 8.0f);
                turn = std::max(-300, std::min(300, turn));
                if (onMouseMoveRelative) onMouseMoveRelative(turn, 0);
            }
        } else if (m_enableArrowHeading && m_currentHeading >= 0) {
            navigateByArrow();
        }
        auto keys = angleToKeys(angle);
        releaseKeys(m_activeKeys);
        pressKeys(keys);
        m_activeKeys = keys;
    }

    m_prevPosX = m_currentX;
    m_prevPosY = m_currentY;
}

float RouteExecutor::computeAngleDeg(float dx, float dy) const
{
    return (float)(atan2(dy, dx) * 180.0 / M_PI);
}

std::vector<std::string> RouteExecutor::angleToKeys(float angleDeg)
{
    std::vector<std::string> keys;
    while (angleDeg > 180) angleDeg -= 360;
    while (angleDeg < -180) angleDeg += 360;
    if (angleDeg >= -22.5 && angleDeg < 22.5) keys.push_back("D");
    else if (angleDeg >= 22.5 && angleDeg < 67.5) { keys.push_back("D"); keys.push_back("S"); }
    else if (angleDeg >= 67.5 && angleDeg < 112.5) keys.push_back("S");
    else if (angleDeg >= 112.5 && angleDeg < 157.5) { keys.push_back("A"); keys.push_back("S"); }
    else if (angleDeg >= 157.5 || angleDeg < -157.5) keys.push_back("A");
    else if (angleDeg >= -157.5 && angleDeg < -112.5) { keys.push_back("A"); keys.push_back("W"); }
    else if (angleDeg >= -112.5 && angleDeg < -67.5) keys.push_back("W");
    else if (angleDeg >= -67.5 && angleDeg < -22.5) { keys.push_back("D"); keys.push_back("W"); }
    return keys;
}

void RouteExecutor::sendKeyDown(const std::string& key)
{
    BYTE vk = 0;
    if (key == "W") vk = 'W';
    else if (key == "A") vk = 'A';
    else if (key == "S") vk = 'S';
    else if (key == "D") vk = 'D';
    else if (key == "E") vk = 'E';
    else if (key == "F") vk = 'F';
    else if (key == "Esc") vk = VK_ESCAPE;
    else if (key == "Space") vk = VK_SPACE;
    else if (key == "Shift") vk = VK_SHIFT;
    if (vk == 0) return;
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.dwFlags = 0;
    SendInput(1, &input, sizeof(INPUT));
}

void RouteExecutor::sendKeyUp(const std::string& key)
{
    BYTE vk = 0;
    if (key == "W") vk = 'W';
    else if (key == "A") vk = 'A';
    else if (key == "S") vk = 'S';
    else if (key == "D") vk = 'D';
    else if (key == "E") vk = 'E';
    else if (key == "F") vk = 'F';
    else if (key == "Esc") vk = VK_ESCAPE;
    else if (key == "Space") vk = VK_SPACE;
    else if (key == "Shift") vk = VK_SHIFT;
    if (vk == 0) return;
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(INPUT));
}

void RouteExecutor::pressKeys(const std::vector<std::string>& keys)
{ for (const auto& k : keys) sendKeyDown(k); }

void RouteExecutor::releaseKeys(const std::vector<std::string>& keys)
{ for (const auto& k : keys) sendKeyUp(k); }

void RouteExecutor::releaseAllKeys()
{
    releaseKeys(m_activeKeys);
    m_activeKeys.clear();
    for (const auto& k : {"W", "A", "S", "D"}) sendKeyUp(k);
}

float RouteExecutor::distance(float x1, float y1, float x2, float y2) const
{
    float dx = x2 - x1; float dy = y2 - y1;
    return (float)sqrt(dx * dx + dy * dy);
}
