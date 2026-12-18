#pragma once
#include <string>
#include <vector>
#include <opencv2/core.hpp>
#include <opencv2/features2d.hpp>

// ============================================================
// 地图定位结果
// ============================================================

struct MapPosition {
    bool found = false;
    float x = 0;           // 匹配到的地图坐标 X
    float y = 0;           // 匹配到的地图坐标 Y
    float confidence = 0;  // 匹配置信度 (0~1)
    int matchCount = 0;    // 匹配关键点数
    int inliers = 0;       // RANSAC 内点数
};

// ============================================================
// 地图定位追踪器
// ============================================================

class MapPositionTracker {
public:
    MapPositionTracker();
    ~MapPositionTracker();

    // 加载参考地图 + 预提取特征
    bool loadMap(const std::string& mapImagePath, int nFeatures = 8000);

    // 从缓存文件加载预提取的特征（更快启动）
    bool loadFeatures(const std::string& kpPath, const std::string& descPath);

    // 保存特征到缓存文件
    bool saveFeatures(const std::string& kpPath, const std::string& descPath);

    // 是否已加载
    bool isLoaded() const { return m_loaded; }

    // 匹配小地图图像，返回世界坐标
    // minimapBGR: 小地图截图 (BGR格式, OpenCV Mat)
    // prevX/prevY: 上一帧位置（用于局部搜索优化，-1=不限制）
    MapPosition match(const cv::Mat& minimapBGR, float prevX = -1, float prevY = -1);

    // 参考地图尺寸
    int mapWidth() const { return m_mapImage.cols; }
    int mapHeight() const { return m_mapImage.rows; }

private:
    cv::Ptr<cv::ORB> m_orb;
    cv::Ptr<cv::DescriptorMatcher> m_matcher;

    cv::Mat m_mapImage;                    // 参考地图（灰度）
    std::vector<cv::KeyPoint> m_mapKeypoints;
    cv::Mat m_mapDescriptors;

    bool m_loaded = false;
    int m_nFeatures = 8000;

    // KNN 匹配参数
    float m_ratioThreshold = 0.75f;        // Lowe's ratio test
    int m_minMatchCount = 8;               // 最少好匹配数
    float m_ransacThreshold = 5.0f;        // RANSAC 重投影误差
    int m_minInliers = 5;                  // 最少内点数
};
