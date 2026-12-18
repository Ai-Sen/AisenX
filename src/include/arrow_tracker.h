#pragma once
#include <opencv2/core.hpp>

// ============================================================
// 箭头朝向检测器 — HSV阈值 + 椭圆拟合
// 移植自 GameAuto route_planner.py:get_arrow_heading()
//
// 检测小地图中心玩家箭头的朝向角度
// 返回 0-360 度 (0=北/上, 顺时针)
// ============================================================

class ArrowTracker {
public:
    ArrowTracker();

    // 检测小地图中心箭头朝向
    // minimapBGR: 小地图截图 (BGR)
    // 返回: 0-360度 (0=北/上, 顺时针), 失败返回 -1
    float detectHeading(const cv::Mat& minimapBGR);

    // 参数设置
    void setCropSize(int size) { m_cropSize = size; }
    void setHSVRange(int hLow, int hHigh, int sLow, int sHigh, int vLow, int vHigh);
    void setMinArea(int area) { m_minArea = area; }

private:
    // 裁剪区域大小 (中心正方形)
    int m_cropSize = 40;

    // HSV 阈值 (白色箭头)
    cv::Scalar m_hsvLower = cv::Scalar(0, 0, 200);
    cv::Scalar m_hsvUpper = cv::Scalar(180, 40, 255);

    // 最小轮廓面积 (过滤噪声)
    int m_minArea = 30;

    // EMA 平滑
    bool m_hasPrev = false;
    float m_prevHeading = 0;
    float m_emaAlpha = 0.3f;

    // 角度平滑 (处理 359→1 度的跳变)
    float smoothAngle(float newAngle);
};
