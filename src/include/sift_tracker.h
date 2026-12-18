#pragma once
#include <string>
#include <vector>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/features2d.hpp>
#include <opencv2/calib3d.hpp>

struct SiftTrackResult {
    bool tracked = false;      // 是否成功定位
    float mapX = 0;            // 大图像素 X
    float mapY = 0;            // 大图像素 Y
    bool inertial = false;     // 是否惯性保持(非真实匹配)
    int matchCount = 0;        // 匹配点数
};

class SiftTracker {
public:
    SiftTracker();
    ~SiftTracker();

    // 初始化: 加载大地图图片并提取/缓存 SIFT 锚点
    // mapPath: 大地图逻辑图路径
    // anchorsPath: 锚点缓存路径 (首次运行时生成)
    // mapNFeatures: 大地图 SIFT 特征数上限
    bool init(const std::string& mapPath, const std::string& anchorsPath,
              int mapNFeatures);

    // 追踪一帧: 截取屏幕上的小地图区域进行 SIFT 匹配
    // screenX/Y/W/H: 屏幕上的小地图区域
    // outX/outY: 输出的大图像素坐标
    bool trackFrame(int screenX, int screenY, int screenW, int screenH,
                    SiftTrackResult& result);

    // 重置追踪状态 (传送后调用)
    void reset();

    // 参数设置
    void setSiftNFeatures(int n) { m_queryNFeatures = n; }
    void setMatchRatio(float r) { m_matchRatio = r; }
    void setMinMatchCount(int n) { m_minMatchCount = n; }
    void setRansacThreshold(float t) { m_ransacThreshold = t; }
    void setLocalSearchRadius(int r) { m_localSearchRadius = r; }
    void setForceRelocAfterLost(int n) { m_forceRelocAfterLost = n; }
    void setClaheLimit(float l) { m_claheLimit = l; }
    void setQueryMaxEdge(int e) { m_queryMaxEdge = e; }

    // 状态查询
    float getLastX() const { return m_lastX; }
    float getLastY() const { return m_lastY; }
    int getLostFrames() const { return m_lostFrames; }
    bool isInitialized() const { return m_initialized; }

private:
    // 大地图数据
    cv::Mat m_mapImage;                // 大地图灰度图
    cv::Mat m_mapMask;                 // 大地图有效区域掩膜
    std::vector<cv::KeyPoint> m_mapKp; // 大地图所有锚点
    cv::Mat m_mapDes;                  // 大地图 SIFT 描述子
    cv::Mat m_kpXy;                    // Nx2 float32, 锚点坐标
    int m_mapW = 0, m_mapH = 0;

    // SIFT 检测器
    cv::Ptr<cv::SIFT> m_mapDetector;   // 大地图用
    cv::Ptr<cv::SIFT> m_queryDetector; // 小地图用
    cv::Ptr<cv::FlannBasedMatcher> m_flannMatcher;
    cv::Ptr<cv::BFMatcher> m_bfMatcher;

    // CLAHE 增强
    cv::Ptr<cv::CLAHE> m_clahe;

    // 追踪状态
    float m_lastX = -1, m_lastY = -1;
    int m_lostFrames = 0;
    bool m_teleportPending = false;
    int m_blackoutFrames = 0;
    bool m_initialized = false;

    // 参数
    int m_queryNFeatures = 360;
    int m_mapNFeatures = 120000;
    float m_matchRatio = 0.86f;
    int m_minMatchCount = 6;
    float m_ransacThreshold = 8.0f;
    int m_localSearchRadius = 400;
    int m_forceRelocAfterLost = 10;
    float m_claheLimit = 3.0f;
    int m_queryMaxEdge = 224;
    int m_bfBelow = 3500;
    int m_flannChecks = 22;

    // 内部方法
    bool loadOrBuildAnchors(const std::string& mapPath,
                            const std::string& anchorsPath, int nFeatures);
    bool saveAnchors(const std::string& path);
    bool loadAnchors(const std::string& path);

    cv::Mat preprocessQuery(const cv::Mat& rawBgr);
    bool isBlackout(const cv::Mat& gray);
    cv::Mat makeEllipseMask(int w, int h);

    bool matchSiftLocal(const cv::Mat& queryGray, float& outX, float& outY,
                        int& matchCount);
    bool matchSiftFull(const cv::Mat& queryGray, float& outX, float& outY,
                       int& matchCount);
    bool tryHomography(const std::vector<cv::KeyPoint>& queryKp,
                       const cv::Mat& queryDes,
                       const std::vector<cv::KeyPoint>& trainKp,
                       const cv::Mat& trainDes,
                       float queryCenterX, float queryCenterY,
                       float& outX, float& outY, int& inlierCount);

    // 截屏
    cv::Mat captureScreenRegion(int x, int y, int w, int h);
};
