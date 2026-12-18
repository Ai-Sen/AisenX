#include "arrow_tracker.h"
#include <opencv2/imgproc.hpp>
#include <cmath>

// ============================================================
// 构造函数
// ============================================================

ArrowTracker::ArrowTracker() = default;

// ============================================================
// HSV 范围设置
// ============================================================

void ArrowTracker::setHSVRange(int hLow, int hHigh, int sLow, int sHigh, int vLow, int vHigh)
{
    m_hsvLower = cv::Scalar(hLow, sLow, vLow);
    m_hsvUpper = cv::Scalar(hHigh, sHigh, vHigh);
}

// ============================================================
// 角度平滑 (EMA, 处理 359→1 跳变)
// ============================================================

float ArrowTracker::smoothAngle(float newAngle)
{
    if (!m_hasPrev) {
        m_prevHeading = newAngle;
        m_hasPrev = true;
        return newAngle;
    }

    // 处理角度环绕 (359度和1度的实际差是2度, 不是358度)
    float diff = newAngle - m_prevHeading;
    if (diff > 180) diff -= 360;
    if (diff < -180) diff += 360;

    float smoothed = m_prevHeading + m_emaAlpha * diff;
    if (smoothed < 0) smoothed += 360;
    if (smoothed >= 360) smoothed -= 360;

    m_prevHeading = smoothed;
    return smoothed;
}

// ============================================================
// 核心检测
// ============================================================

float ArrowTracker::detectHeading(const cv::Mat& minimapBGR)
{
    if (minimapBGR.empty()) return -1;

    int sz = minimapBGR.rows;
    int half = m_cropSize / 2;
    int cx = sz / 2;
    int cy = sz / 2;

    // 裁剪中心区域
    int x1 = std::max(0, cx - half);
    int y1 = std::max(0, cy - half);
    int x2 = std::min(minimapBGR.cols, cx + half);
    int y2 = std::min(minimapBGR.rows, cy + half);

    if (x2 <= x1 || y2 <= y1) return -1;

    cv::Mat crop = minimapBGR(cv::Range(y1, y2), cv::Range(x1, x2));

    // HSV 颜色阈值
    cv::Mat hsv, mask;
    cv::cvtColor(crop, hsv, cv::COLOR_BGR2HSV);
    cv::inRange(hsv, m_hsvLower, m_hsvUpper, mask);

    // 形态学去噪: CLOSE + OPEN
    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3));
    cv::morphologyEx(mask, mask, cv::MORPH_CLOSE, kernel, cv::Point(-1, -1), 1);
    cv::morphologyEx(mask, mask, cv::MORPH_OPEN, kernel, cv::Point(-1, -1), 1);

    // 找轮廓
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    if (contours.empty()) return -1;

    // 过滤面积太小的噪声
    std::vector<cv::Point>* largest = nullptr;
    double maxArea = 0;
    for (auto& c : contours) {
        double area = cv::contourArea(c);
        if (area >= m_minArea && area > maxArea) {
            maxArea = area;
            largest = &c;
        }
    }

    if (!largest) return -1;

    float angle = 0;
    if (largest->size() < 5) {
        // 点数不足拟合椭圆，用 minAreaRect
        cv::RotatedRect rect = cv::minAreaRect(*largest);
        angle = rect.angle;
    } else {
        // 拟合椭圆
        cv::RotatedRect ellipse = cv::fitEllipse(*largest);
        angle = ellipse.angle;  // OpenCV 椭圆角度: 0-180
    }

    // OpenCV角度 → 罗盘朝向
    // OpenCV: 0°=水平, 90°=垂直
    // 我们: 0°=北(上), 90°=东(右), 顺时针
    float heading = std::fmod(90.0f - angle + 360.0f, 360.0f);

    // EMA 平滑
    heading = smoothAngle(heading);

    return heading;
}
