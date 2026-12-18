#include "map_position_tracker.h"
#include "image_match.h"
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/features2d.hpp>
#include <opencv2/calib3d.hpp>
#include <fstream>
#include <cmath>

// ImageData (RGBA) → cv::Mat (灰度)
static cv::Mat imageDataToGray(const ImageData& img) {
    if (img.width <= 0 || img.height <= 0) return {};
    cv::Mat rgba(img.height, img.width, CV_8UC4, (void*)img.pixels.data());
    cv::Mat gray;
    cv::cvtColor(rgba, gray, cv::COLOR_BGR2GRAY);
    return gray;
}

MapPositionTracker::MapPositionTracker()
{
    m_orb = cv::ORB::create(m_nFeatures);
    m_matcher = cv::DescriptorMatcher::create(cv::DescriptorMatcher::BRUTEFORCE_HAMMING);
}

MapPositionTracker::~MapPositionTracker() = default;

// ============================================================
// 加载参考地图 + 提取特征
// ============================================================

bool MapPositionTracker::loadMap(const std::string& mapImagePath, int nFeatures)
{
    m_nFeatures = nFeatures;
    m_orb = cv::ORB::create(nFeatures);

    ImageData imgData = LoadPNG(mapImagePath);
    m_mapImage = imageDataToGray(imgData);
    if (m_mapImage.empty()) return false;

    m_orb->detectAndCompute(m_mapImage, cv::noArray(), m_mapKeypoints, m_mapDescriptors);
    if (m_mapKeypoints.empty() || m_mapDescriptors.empty()) return false;

    m_loaded = true;
    return true;
}

// ============================================================
// 特征缓存 — 加载
// ============================================================

bool MapPositionTracker::loadFeatures(const std::string& kpPath, const std::string& descPath)
{
    // 读取关键点
    std::ifstream kpf(kpPath, std::ios::binary);
    if (!kpf.is_open()) return false;

    int count = 0;
    kpf.read(reinterpret_cast<char*>(&count), sizeof(int));
    if (count <= 0 || count > 500000) return false;

    // 读取地图尺寸
    int mapW = 0, mapH = 0;
    kpf.read(reinterpret_cast<char*>(&mapW), sizeof(int));
    kpf.read(reinterpret_cast<char*>(&mapH), sizeof(int));

    m_mapKeypoints.resize(count);
    for (int i = 0; i < count; i++) {
        float x, y, size, angle;
        int octave;
        kpf.read(reinterpret_cast<char*>(&x), sizeof(float));
        kpf.read(reinterpret_cast<char*>(&y), sizeof(float));
        kpf.read(reinterpret_cast<char*>(&size), sizeof(float));
        kpf.read(reinterpret_cast<char*>(&angle), sizeof(float));
        kpf.read(reinterpret_cast<char*>(&octave), sizeof(int));
        m_mapKeypoints[i] = cv::KeyPoint(x, y, size, angle, octave);
    }
    kpf.close();

    // 读取描述子（从二进制文件）
    std::ifstream df(descPath, std::ios::binary);
    if (!df.is_open()) {
        m_mapKeypoints.clear();
        return false;
    }
    int descRows = 0, descCols = 0;
    df.read(reinterpret_cast<char*>(&descRows), sizeof(int));
    df.read(reinterpret_cast<char*>(&descCols), sizeof(int));
    if (descRows != count || descCols != 32) {
        m_mapKeypoints.clear();
        return false;
    }
    m_mapDescriptors.create(descRows, descCols, CV_8U);
    df.read(reinterpret_cast<char*>(m_mapDescriptors.data), descRows * descCols);
    df.close();

    // 重建地图图像（灰度占位，实际匹配不需要原图）
    if (mapW > 0 && mapH > 0) {
        m_mapImage = cv::Mat(mapH, mapW, CV_8UC1, cv::Scalar(0));
    }

    m_loaded = true;
    return true;
}

// ============================================================
// 特征缓存 — 保存
// ============================================================

bool MapPositionTracker::saveFeatures(const std::string& kpPath, const std::string& descPath)
{
    if (!m_loaded) return false;

    // 保存关键点
    std::ofstream kpf(kpPath, std::ios::binary);
    if (!kpf.is_open()) return false;

    int count = (int)m_mapKeypoints.size();
    kpf.write(reinterpret_cast<const char*>(&count), sizeof(int));

    int mapW = m_mapImage.cols, mapH = m_mapImage.rows;
    kpf.write(reinterpret_cast<const char*>(&mapW), sizeof(int));
    kpf.write(reinterpret_cast<const char*>(&mapH), sizeof(int));

    for (const auto& kp : m_mapKeypoints) {
        float x = kp.pt.x, y = kp.pt.y, size = kp.size, angle = kp.angle;
        int octave = kp.octave;
        kpf.write(reinterpret_cast<const char*>(&x), sizeof(float));
        kpf.write(reinterpret_cast<const char*>(&y), sizeof(float));
        kpf.write(reinterpret_cast<const char*>(&size), sizeof(float));
        kpf.write(reinterpret_cast<const char*>(&angle), sizeof(float));
        kpf.write(reinterpret_cast<const char*>(&octave), sizeof(int));
    }
    kpf.close();

    // 保存描述子为二进制
    std::ofstream df(descPath, std::ios::binary);
    if (!df.is_open()) return false;
    int descRows = m_mapDescriptors.rows, descCols = m_mapDescriptors.cols;
    df.write(reinterpret_cast<const char*>(&descRows), sizeof(int));
    df.write(reinterpret_cast<const char*>(&descCols), sizeof(int));
    df.write(reinterpret_cast<const char*>(m_mapDescriptors.data), descRows * descCols);
    df.close();

    return true;
}

// ============================================================
// 核心匹配逻辑
// ============================================================

MapPosition MapPositionTracker::match(const cv::Mat& minimapBGR, float prevX, float prevY)
{
    MapPosition result;
    if (!m_loaded || minimapBGR.empty()) return result;

    // 转灰度
    cv::Mat minimapGray;
    if (minimapBGR.channels() >= 3)
        cv::cvtColor(minimapBGR, minimapGray, cv::COLOR_BGR2GRAY);
    else
        minimapGray = minimapBGR;

    // 提取小地图特征
    std::vector<cv::KeyPoint> miniKeypoints;
    cv::Mat miniDescriptors;
    m_orb->detectAndCompute(minimapGray, cv::noArray(), miniKeypoints, miniDescriptors);

    if (miniKeypoints.empty() || miniDescriptors.empty()) return result;

    // KNN 匹配 (k=2 for Lowe's ratio test)
    std::vector<std::vector<cv::DMatch>> knnMatches;
    m_matcher->knnMatch(miniDescriptors, m_mapDescriptors, knnMatches, 2);

    // Lowe's ratio test
    std::vector<cv::DMatch> goodMatches;
    for (const auto& m : knnMatches) {
        if (m.size() == 2 && m[0].distance < m_ratioThreshold * m[1].distance) {
            goodMatches.push_back(m[0]);
        }
    }

    result.matchCount = (int)goodMatches.size();
    if ((int)goodMatches.size() < m_minMatchCount) return result;

    // 提取匹配点坐标
    std::vector<cv::Point2f> srcPts, dstPts;
    for (const auto& m : goodMatches) {
        srcPts.push_back(miniKeypoints[m.queryIdx].pt);
        dstPts.push_back(m_mapKeypoints[m.trainIdx].pt);
    }

    // RANSAC 求单应矩阵
    cv::Mat inlierMask;
    cv::Mat H = cv::findHomography(srcPts, dstPts, cv::RANSAC, m_ransacThreshold, inlierMask);
    if (H.empty()) return result;

    // 统计内点
    int inliers = 0;
    if (!inlierMask.empty()) {
        for (int i = 0; i < inlierMask.rows; i++) {
            if (inlierMask.at<uchar>(i)) inliers++;
        }
    }
    result.inliers = inliers;
    if (inliers < m_minInliers) return result;

    // 透视变换小地图中心点 → 地图坐标
    float cx = minimapGray.cols / 2.0f;
    float cy = minimapGray.rows / 2.0f;
    std::vector<cv::Point2f> center = {{cx, cy}};
    std::vector<cv::Point2f> mapped;
    cv::perspectiveTransform(center, mapped, H);

    result.found = true;
    result.x = mapped[0].x;
    result.y = mapped[0].y;
    result.confidence = std::min(1.0f, inliers / 20.0f);  // 20个内点=满分

    return result;
}
