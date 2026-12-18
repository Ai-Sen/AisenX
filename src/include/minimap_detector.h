#pragma once
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

// ============================================================
// 小地图自动检测器 — 霍夫圆检测 + 缓存验证
// 移植自 GameAuto minimap_detector.py
// ============================================================

class MinimapDetector {
public:
    MinimapDetector();

    // 检测小地图位置 (screenBGR: 全屏截图 BGR)
    // 返回裁剪区域 (x, y, w, h)，失败返回空 Rect
    cv::Rect detect(const cv::Mat& screenBGR);

    // 快速验证缓存位置是否仍然有效
    bool verifyCached(const cv::Mat& screenBGR);

    // 清除缓存，强制下次重新检测
    void reset();

    // 是否有缓存结果
    bool hasCached() const { return m_cachedRegion.width > 0; }
    cv::Rect getCachedRegion() const { return m_cachedRegion; }

    // 参数设置
    void setRadiusRange(int minR, int maxR) { m_minRadius = minR; m_maxRadius = maxR; m_targetRadius = (minR + maxR) / 2; }
    void setSearchROI(float topRatio, float bottomRatio, float leftRatio);

private:
    cv::Rect detectFull(const cv::Mat& screenBGR);
    cv::Point3i pickBestCircle(const std::vector<cv::Vec3f>& circles,
                               const cv::Size& roiSize, int offsetX, int offsetY);

    // 检测参数
    double m_dp = 1.2;
    int m_minDist = 150;
    double m_param1 = 100.0;
    double m_param2 = 25.0;
    int m_minRadius = 40;
    int m_maxRadius = 130;
    int m_targetRadius = 85;

    // 搜索 ROI (屏幕比例)
    float m_roiTopRatio = 0.0f;
    float m_roiBottomRatio = 0.4f;
    float m_roiLeftRatio = 0.5f;

    // 缓存
    cv::Rect m_cachedRegion;
    int m_cacheFailCount = 0;
    int m_maxCacheFails = 10;

    // 分辨率缩放因子 (基于1920x1080基准)
    float m_scaleFactor = 1.0f;
    void updateScaleFactor(int screenW, int screenH);
};
