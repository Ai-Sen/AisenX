#pragma once
#include <string>
#include <opencv2/core.hpp>

// 前向声明 (避免在头文件引入 onnxruntime 头)
struct OrtSession;
struct OrtEnv;
struct OrtMemoryInfo;

// ============================================================
// LoFTR ONNX 定位器
// 移植自 GameAuto hybrid_positioner.py
//
// 用 LoFTR (Transformer特征匹配) 做小地图→大地图定位
// 核心优化: 800px局部窗口搜索 (不搜全图)
// ============================================================

struct MapPosition;

class LoFtrPositioner {
public:
    LoFtrPositioner();
    ~LoFtrPositioner();

    // 加载 LoFTR ONNX 模型
    bool loadModel(const std::string& modelPath);

    // 加载大地图 (BGR)
    bool loadMap(const std::string& mapImagePath);

    // 从外部设置大地图 (已有 cv::Mat)
    void setMap(const cv::Mat& mapImageBGR);

    // 设置初始位置 (大图像素坐标)
    void initPosition(float x, float y);

    // 核心匹配: 小地图 → 大地图坐标
    // minimapBGR: 小地图截图 (BGR)
    // 返回匹配结果 (同 MapPositionTracker 的 MapPosition)
    // 包含 found, x, y, confidence, matchCount, inliers
    bool match(const cv::Mat& minimapBGR, float& outX, float& outY, int& outInliers);

    // 是否已加载
    bool isLoaded() const { return m_loaded; }
    bool hasPosition() const { return m_hasPosition; }
    float getLastX() const { return m_lastX; }
    float getLastY() const { return m_lastY; }

    // 参数
    void setLocalWindowSize(int size) { m_localWindowSize = size; }
    void setConfidenceThreshold(float t) { m_confidenceThreshold = t; }
    void setMinInlierRatio(float r) { m_minInlierRatio = r; }

private:
    // LoFTR 预处理: BGR→灰度→resize(8倍数)→/255→float32
    cv::Mat preprocess(const cv::Mat& imgBGR);

    // 环形遮罩: 去除中心箭头
    cv::Mat makeDonutMask(int h, int w);

    // ONNX Runtime 资源
    OrtSession* m_session = nullptr;
    OrtEnv* m_env = nullptr;
    OrtMemoryInfo* m_memInfo = nullptr;
    char* m_inputName0 = nullptr;
    char* m_inputName1 = nullptr;
    char* m_outputNameK0 = nullptr;
    char* m_outputNameK1 = nullptr;
    char* m_outputNameConf = nullptr;

    // 大地图
    cv::Mat m_mapBGR;
    cv::Mat m_mapGray;
    int m_mapW = 0, m_mapH = 0;

    // 位置状态
    float m_lastX = -1, m_lastY = -1;
    bool m_hasPosition = false;
    bool m_loaded = false;

    // 参数
    int m_localWindowSize = 800;     // 局部搜索窗口 (来自 GameAuto)
    float m_confidenceThreshold = 0.2f;
    float m_minInlierRatio = 0.15f;  // 15%
    int m_refSize = 174;             // 小地图基准尺寸 (1920x1080)

    void release();
};
