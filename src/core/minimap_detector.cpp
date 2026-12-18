#include "minimap_detector.h"
#include <algorithm>
#include <cmath>

// ============================================================
// 构造函数
// ============================================================

MinimapDetector::MinimapDetector() = default;

// ============================================================
// 分辨率缩放
// ============================================================

void MinimapDetector::updateScaleFactor(int screenW, int screenH)
{
    // 基于1920x1080的参考分辨率
    m_scaleFactor = (screenW + screenH) / (1920.0f + 1080.0f);

    // 按分辨率缩放检测参数
    m_minDist = static_cast<int>(150 * m_scaleFactor);
    m_minRadius = static_cast<int>(40 * m_scaleFactor);
    m_maxRadius = static_cast<int>(130 * m_scaleFactor);
    m_targetRadius = static_cast<int>(85 * m_scaleFactor);
}

void MinimapDetector::setSearchROI(float topRatio, float bottomRatio, float leftRatio)
{
    m_roiTopRatio = topRatio;
    m_roiBottomRatio = bottomRatio;
    m_roiLeftRatio = leftRatio;
}

// ============================================================
// 主检测接口
// ============================================================

cv::Rect MinimapDetector::detect(const cv::Mat& screenBGR)
{
    if (screenBGR.empty()) return cv::Rect();

    // 更新缩放因子
    updateScaleFactor(screenBGR.cols, screenBGR.rows);

    // 优先验证缓存位置（快速）
    if (m_cachedRegion.width > 0) {
        if (verifyCached(screenBGR)) {
            return m_cachedRegion;
        }
        m_cacheFailCount++;
        if (m_cacheFailCount < m_maxCacheFails) {
            return m_cachedRegion;  // 容忍几帧失败
        }
    }

    // 完整检测
    cv::Rect region = detectFull(screenBGR);
    if (region.width > 0) {
        m_cachedRegion = region;
        m_cacheFailCount = 0;
        return region;
    }

    // 回退到缓存
    return m_cachedRegion;
}

// ============================================================
// 完整霍夫圆检测
// ============================================================

cv::Rect MinimapDetector::detectFull(const cv::Mat& screenBGR)
{
    int h = screenBGR.rows;
    int w = screenBGR.cols;

    // 裁剪 ROI（右上角）
    int y1 = static_cast<int>(h * m_roiTopRatio);
    int y2 = static_cast<int>(h * m_roiBottomRatio);
    int x1 = static_cast<int>(w * m_roiLeftRatio);

    if (y2 <= y1 || x1 >= w) return cv::Rect();

    cv::Mat roi = screenBGR(cv::Range(y1, y2), cv::Range(x1, w));

    // 灰度 + 高斯模糊
    cv::Mat gray, blurred;
    cv::cvtColor(roi, gray, cv::COLOR_BGR2GRAY);
    cv::GaussianBlur(gray, blurred, cv::Size(9, 9), 2);

    // 霍夫圆检测
    std::vector<cv::Vec3f> circles;
    cv::HoughCircles(blurred, circles, cv::HOUGH_GRADIENT,
                     m_dp, m_minDist, m_param1, m_param2,
                     m_minRadius, m_maxRadius);

    if (circles.empty()) return cv::Rect();

    // 选最佳候选圆
    cv::Point3i best = pickBestCircle(circles, roi.size(), x1, y1);
    if (best.x < 0) return cv::Rect();

    int cx = best.x;
    int cy = best.y;
    int r = best.z;

    // 计算正方形裁剪区域（留5px余量）
    int margin = 5;
    int rx = std::max(0, cx - r - margin);
    int ry = std::max(0, cy - r - margin);
    int rw = 2 * r + 2 * margin;
    int rh = 2 * r + 2 * margin;

    // 边界检查
    if (rx + rw > w) rw = w - rx;
    if (ry + rh > h) rh = h - ry;
    if (rw <= 0 || rh <= 0) return cv::Rect();

    return cv::Rect(rx, ry, rw, rh);
}

// ============================================================
// 选最佳小地图圆
// ============================================================

cv::Point3i MinimapDetector::pickBestCircle(const std::vector<cv::Vec3f>& circles,
                                             const cv::Size& roiSize, int offsetX, int offsetY)
{
    int roiW = roiSize.width;
    float bestScore = 1e9f;
    cv::Point3i best(-1, -1, -1);

    for (const auto& c : circles) {
        int cx = static_cast<int>(c[0]);
        int cy = static_cast<int>(c[1]);
        int r = static_cast<int>(c[2]);

        // 边界检查：不能太靠近边缘
        if (cx - r < 5 || cy - r < 5) continue;

        // 评分：越小越好
        // 1. 半径偏差（权重高）
        float rDiff = std::abs(r - m_targetRadius) * 3.0f;
        // 2. 离右上角的距离（偏好右上角）
        float distToTopRight = static_cast<float>((roiW - cx) + cy);

        float score = rDiff + distToTopRight * 0.1f;
        if (score < bestScore) {
            bestScore = score;
            best = cv::Point3i(cx + offsetX, cy + offsetY, r);
        }
    }

    return best;
}

// ============================================================
// 快速验证缓存位置
// ============================================================

bool MinimapDetector::verifyCached(const cv::Mat& screenBGR)
{
    if (m_cachedRegion.width <= 0) return false;

    int x = m_cachedRegion.x;
    int y = m_cachedRegion.y;
    int w = m_cachedRegion.width;
    int h = m_cachedRegion.height;

    // 边界检查
    if (x < 0 || y < 0 || x + w > screenBGR.cols || y + h > screenBGR.rows)
        return false;

    cv::Mat crop = screenBGR(cv::Range(y, y + h), cv::Range(x, x + w));
    cv::Mat gray;
    cv::cvtColor(crop, gray, cv::COLOR_BGR2GRAY);

    // 检查中心区域是否有内容（不是纯黑/纯白）
    int cx1 = w / 4, cx2 = 3 * w / 4;
    int cy1 = h / 4, cy2 = 3 * h / 4;
    cv::Mat center = gray(cv::Range(cy1, cy2), cv::Range(cx1, cx2));
    cv::Scalar meanVal = cv::mean(center);
    if (meanVal[0] < 10 || meanVal[0] > 250) return false;

    // 检查边缘是否比中心暗（小地图边框特征）
    cv::Mat edges = gray(cv::Range(2, h - 2), cv::Range(2, w - 2));
    cv::Scalar edgeMean = cv::mean(edges);
    cv::Scalar centerMean = cv::mean(center);

    // 边框应该比中心暗
    if (edgeMean[0] > centerMean[0] * 1.5) return false;

    return true;
}

// ============================================================
// 重置
// ============================================================

void MinimapDetector::reset()
{
    m_cachedRegion = cv::Rect();
    m_cacheFailCount = 0;
}
