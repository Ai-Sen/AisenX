#include "mining_engine.h"
#include "yolo_detect.h"
#include "image_match.h"
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <algorithm>
#include <random>
#include <windows.h>

// ============================================================
// 构造/析构
// ============================================================

MiningEngine::MiningEngine() = default;
MiningEngine::~MiningEngine() { stop(); }

// ============================================================
// 时间工具
// ============================================================

unsigned long long MiningEngine::currentTimeMs()
{
    return GetTickCount64();
}

// ============================================================
// 控制
// ============================================================

void MiningEngine::start()
{
    m_running = true;
    m_paused = false;
    m_state = MineState::Searching;
    m_hasTarget = false;
    m_lostCount = 0;
    m_mineCount = 0;
    m_detectCount = 0;
    m_routeMineCount = 0;
    m_avoidCooldown = 0;
    m_forceStop = false;
    m_lastMineTime = 0;
}

void MiningEngine::stop()
{
    m_running = false;
    m_state = MineState::Idle;
    m_hasTarget = false;
    if (onKeyUp) {
        onKeyUp("w");
        onKeyUp("shift");
    }
}

void MiningEngine::pause() { m_paused = true; }
void MiningEngine::resume() { m_paused = false; }

// ============================================================
// 目标匹配
// ============================================================

OreDetection MiningEngine::findBestTarget(const std::vector<OreDetection>& ores, int screenCX, int screenCY)
{
    if (ores.empty()) return {};
    return *std::min_element(ores.begin(), ores.end(),
        [screenCX, screenCY](const OreDetection& a, const OreDetection& b) {
            float da = std::hypot(a.center.x - screenCX, a.center.y - screenCY);
            float db = std::hypot(b.center.x - screenCX, b.center.y - screenCY);
            return da < db;
        });
}

OreDetection MiningEngine::matchLocked(const std::vector<OreDetection>& ores, const cv::Point2f& lockedPos)
{
    float bestDist = m_cfg.lockedMatchMaxDist;
    OreDetection best;
    bool found = false;
    for (const auto& o : ores) {
        float d = std::hypot(o.center.x - lockedPos.x, o.center.y - lockedPos.y);
        if (d < bestDist) {
            bestDist = d;
            best = o;
            found = true;
        }
    }
    return found ? best : OreDetection{};
}

// ============================================================
// 转向计算 (移植自 automator.py:calc_turn)
// scale = turn_scale * (1 - exp(-dist / turn_decay))
// ============================================================

void MiningEngine::calcTurn(float dx, float dy, float& outDx, float& outDy)
{
    float dist = std::hypot(dx, dy);
    if (dist < m_cfg.deadZone) {
        outDx = outDy = 0;
        return;
    }

    float scale = m_cfg.turnScale * (1.0f - std::exp(-dist / m_cfg.turnDecay));
    float cap = std::min(m_cfg.turnCap, dist * scale);
    if (cap < 1) {
        outDx = outDy = 0;
        return;
    }

    outDx = std::max(-cap, std::min(cap, dx * scale));
    outDy = std::max(-cap, std::min(cap, dy * scale));
}

void MiningEngine::fastTurn(float dx, float dy, float& outDx, float& outDy)
{
    float cap = m_cfg.fastTurnCap;
    outDx = std::max(-cap, std::min(cap, dx * m_cfg.fastTurnFactor));
    outDy = std::max(-cap, std::min(cap, dy * m_cfg.fastTurnFactor));
}

// ============================================================
// 距离估算: bbox高度 / 屏幕高度
// ============================================================

float MiningEngine::estimateDistanceRatio(const OreDetection& ore, int screenH)
{
    if (screenH <= 0) return 1.0f;
    float bboxH = static_cast<float>(ore.bbox.height);
    return bboxH / screenH;
}

// ============================================================
// 精确瞄准 (移植自 automator.py:do_mine 的瞄准部分)
// factor = max(0.55, 1.0 - exp(-mag / 80))
// ============================================================

void MiningEngine::doAim(const OreDetection& target, int screenCX, int screenCY)
{
    float fx = target.center.x - screenCX;
    float fy = target.center.y - screenCY;

    // 1px 内认为已对准
    if (std::abs(fx) <= 1 && std::abs(fy) <= 1) return;

    float mag = std::hypot(fx, fy);
    float factor = std::max(0.55f, 1.0f - std::exp(-mag / 80.0f));
    int moveX = static_cast<int>(std::round(fx * factor));
    int moveY = static_cast<int>(std::round(fy * factor));

    if (moveX == 0 && moveY == 0 && std::abs(fx) <= 2 && std::abs(fy) <= 2) return;

    if (onMouseMoveRelative) onMouseMoveRelative(moveX, moveY);
}

// ============================================================
// 采集动作
// ============================================================

void MiningEngine::doMine()
{
    if (onLog) onLog("长按采集 2s");
    if (onMouseDown) onMouseDown();
    if (onSleep) onSleep(m_cfg.mineHoldMs);
    if (onMouseUp) onMouseUp();

    m_mineCount++;
    m_routeMineCount++;
    m_lastMineTime = currentTimeMs();
    m_state = MineState::Waiting;
    m_waitEndTime = currentTimeMs() + m_cfg.mineWaitMs;
}

// ============================================================
// 闪避动作
// ============================================================

void MiningEngine::doDodge(float direction, int cooldown)
{
    if (onMouseMoveRelative) onMouseMoveRelative(static_cast<int>(direction), 0);
    m_avoidCooldown = cooldown;
    if (onSleep) onSleep(150);
}

// ============================================================
// 主循环
// ============================================================

bool MiningEngine::tick(const cv::Mat& frame)
{
    if (!m_running || m_paused || !m_modelLoaded) return false;
    if (frame.empty()) return false;

    int screenW = frame.cols;
    int screenH = frame.rows;
    int screenCX = screenW / 2;
    int screenCY = screenH / 2;

    // 等待冷却 (真实时间)
    if (m_state == MineState::Waiting) {
        if (currentTimeMs() >= m_waitEndTime) {
            m_state = MineState::Searching;
            m_hasTarget = false;
            m_lostCount = 0;
        }
        return true;
    }

    // YOLO 检测所有类别
    // YoloDetect 需要 RGBA 像素, 先转换
    cv::Mat rgba;
    cv::cvtColor(frame, rgba, cv::COLOR_BGR2RGBA);
    std::vector<YoloBox> allDets = YoloDetect(rgba.data, frame.cols, frame.rows, m_cfg.confidence, 0.5f);
    m_detectCount++;

    // 分类
    std::vector<OreDetection> ores;
    std::vector<cv::Rect> creatures;
    std::vector<cv::Rect> obstacles;

    for (const auto& d : allDets) {
        OreDetection ore;
        ore.bbox = cv::Rect(d.x, d.y, d.w, d.h);
        ore.center = cv::Point2f(d.centerX, d.centerY);
        ore.confidence = d.confidence;
        ore.area = static_cast<float>(d.w * d.h);

        if (d.className == "ore") ores.push_back(ore);
        else if (d.className == "creature") creatures.push_back(ore.bbox);
        else if (d.className == "obstacle") obstacles.push_back(ore.bbox);
    }

    m_lastOres = ores;

    // 检查采集次数限制
    if (m_routeMineCount >= m_cfg.maxPerRoute) {
        if (onLog) onLog("采矿次数达上限 (" + std::to_string(m_cfg.maxPerRoute) + ")");
        m_running = false;
        return false;
    }

    // 冷却期 (上次采集后3秒内不操作)
    if (currentTimeMs() - m_lastMineTime < 3000 && m_lastMineTime > 0) {
        return true;
    }

    // === 野怪闪避 ===
    if (!creatures.empty() && m_avoidCooldown <= 0) {
        for (const auto& c : creatures) {
            if (std::abs((c.x + c.width / 2) - screenCX) < screenW * m_cfg.creatureDetectRatio) {
                if (onLog) onLog("检测到野怪，闪避");
                float dodge = (std::rand() % 2 == 0) ? -m_cfg.creatureDodgePx : m_cfg.creatureDodgePx;
                doDodge(dodge, m_cfg.creatureCooldownFrames);
                return true;
            }
        }
    }

    // === 障碍物闪避 ===
    if (!obstacles.empty() && m_avoidCooldown <= 0) {
        for (const auto& o : obstacles) {
            if (std::abs((o.x + o.width / 2) - screenCX) < screenW * m_cfg.obstacleDetectRatio) {
                if (onLog) onLog("前方障碍，绕行");
                float dodge = (std::rand() % 2 == 0) ? -m_cfg.obstacleDodgePx : m_cfg.obstacleDodgePx;
                doDodge(dodge, m_cfg.obstacleCooldownFrames);
                return true;
            }
        }
    }

    if (m_avoidCooldown > 0) m_avoidCooldown--;

    // === 目标锁定 ===
    OreDetection det;
    if (m_hasTarget && !ores.empty()) {
        det = matchLocked(ores, m_lockedTarget.center);
        if (det.area > 0) {
            m_lockedTarget = det;
        }
    } else if (!ores.empty()) {
        det = findBestTarget(ores, screenCX, screenCY);
        m_lockedTarget = det;
        m_hasTarget = true;
    }

    // === 没找到矿 ===
    if (det.area <= 0 || ores.empty()) {
        m_lostCount++;

        // 盲挖: 矿刚丢 + 上次在中心 + 冷却OK
        if (m_hasTarget && m_lostCount < 5
            && std::abs(m_lockedTarget.center.x - screenCX) < 40
            && currentTimeMs() - m_lastMineTime > 6000) {
            if (onLog) onLog("盲点采矿");
            m_hasTarget = false;
            m_lostCount = 0;
            doMine();
            return true;
        }

        // 面积大+靠近中心 → 盲挖
        if (m_hasTarget && m_smoothedArea > 2000
            && std::abs(m_lockedTarget.center.x - screenCX) < m_cfg.aimAlignWindow * 2) {
            if (onLog) onLog("近距离盲挖");
            m_hasTarget = false;
            m_lostCount = 0;
            doMine();
            return true;
        }

        // 扫描模式: lost > 20 → 走+左右转
        if (m_lostCount > m_maxLost) {
            m_hasTarget = false;
            if (m_lostCount > m_maxLost + 60) {
                m_lostCount = 0;  // 放弃
            } else {
                if (onKeyDown) onKeyDown("w");
            }
        }

        return m_lostCount <= m_maxLost;  // 搜索中
    }

    // === 检测到矿 ===
    m_lostCount = 0;

    // 初始化跟踪
    if (m_smoothedArea <= 0) {
        m_initialArea = det.area;
        m_smoothedArea = det.area;
    }

    // EMA 平滑面积
    m_smoothedArea = m_smoothedArea * 0.7f + det.area * 0.3f;

    float growth = m_smoothedArea / std::max(m_initialArea, 1.0f);
    float dx = det.center.x - screenCX;
    float dy = det.center.y - screenCY;
    float distRatio = estimateDistanceRatio(det, screenH);

    bool isFar = distRatio < m_cfg.distFarRatio;
    bool isClose = distRatio > m_cfg.distCloseRatio;
    bool growthOk = growth >= m_cfg.growthNeeded;
    bool tooClose = growth < 0.90f && det.area > 2000;

    // === 转向 ===
    if (isFar && std::abs(dx) > 300) {
        float tdx, tdy;
        fastTurn(dx, dy, tdx, tdy);
        if (onMouseMoveRelative) onMouseMoveRelative(static_cast<int>(tdx), static_cast<int>(tdy));
    } else {
        float tdx, tdy;
        calcTurn(dx, dy, tdx, tdy);
        if (tdx != 0 || tdy != 0) {
            if (onMouseMoveRelative) onMouseMoveRelative(static_cast<int>(tdx), static_cast<int>(tdy));
        }
    }

    // === 采集触发 ===
    bool canMine = isClose || growthOk || tooClose;
    if (canMine && std::abs(dx) < m_cfg.aimAlignWindow) {
        // 精确瞄准: 每帧修正一次，直到对准再采集
        if (std::abs(dx) > 1 || std::abs(dy) > 1) {
            // 还没对准，继续瞄准
            doAim(det, screenCX, screenCY);
            // 停步，只转鼠标
            if (onKeyUp) onKeyUp("w");
            return true;
        }

        // 对准了，开始采集
        if (onLog) onLog("触发采矿 dx=" + std::to_string(static_cast<int>(dx))
                         + " growth=" + std::to_string(growth).substr(0, 4) + "x");
        doMine();
        m_smoothedArea = 0;
        m_initialArea = 0;
        m_hasTarget = false;
        return true;
    }

    // === 走路控制 ===
    if (m_forceStop) {
        if (onKeyUp) onKeyUp("w");
        m_forceStop = false;
    } else if (isClose || growthOk || tooClose) {
        // 够近 → 停步，只转鼠标精瞄
        if (onKeyUp) onKeyUp("w");
    } else if (std::abs(dx) < 300) {
        // 矿在前方 → 走
        if (onKeyDown) onKeyDown("w");
    } else {
        if (onKeyUp) onKeyUp("w");
    }

    return true;
}
