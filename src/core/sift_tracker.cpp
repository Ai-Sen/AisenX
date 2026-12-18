#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wingdi.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <random>
#include <fstream>

#include "sift_tracker.h"
#include "image_match.h"

// ImageData -> cv::Mat (RGBA -> 灰度)
static cv::Mat imageDataToGray(const ImageData& img) {
    if (img.width <= 0 || img.height <= 0) return {};
    cv::Mat rgba(img.height, img.width, CV_8UC4, (void*)img.pixels.data());
    cv::Mat gray;
    cv::cvtColor(rgba, gray, cv::COLOR_RGBA2GRAY);
    return gray;
}

// ImageData -> cv::Mat (RGBA -> BGRA, 用于 alpha 通道检查)
static cv::Mat imageDataToBgra(const ImageData& img) {
    if (img.width <= 0 || img.height <= 0) return {};
    // ImageData 存储为 RGBA, OpenCV 默认 BGRA
    cv::Mat rgba(img.height, img.width, CV_8UC4, (void*)img.pixels.data());
    cv::Mat bgra;
    cv::cvtColor(rgba, bgra, cv::COLOR_RGBA2BGRA);
    return bgra;
}

// ============================================================
// 构造/析构
// ============================================================

SiftTracker::SiftTracker() {
    m_clahe = cv::createCLAHE(m_claheLimit, cv::Size(8, 8));
}

SiftTracker::~SiftTracker() = default;

// ============================================================
// 截屏 (复用 image_match.cpp 的 GDI 方式)
// ============================================================

cv::Mat SiftTracker::captureScreenRegion(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return {};

    HDC hScreen = GetDC(nullptr);
    HDC hMem = CreateCompatibleDC(hScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hScreen, w, h);
    HBITMAP hOld = (HBITMAP)SelectObject(hMem, hBmp);

    BitBlt(hMem, 0, 0, w, h, hScreen, x, y, SRCCOPY);

    BITMAPINFOHEADER bi = {};
    bi.biSize = sizeof(bi);
    bi.biWidth = w;
    bi.biHeight = -h;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;

    std::vector<unsigned char> pixels(w * h * 4);
    GetDIBits(hMem, hBmp, 0, h, pixels.data(), (BITMAPINFO*)&bi, DIB_RGB_COLORS);

    SelectObject(hMem, hOld);
    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);

    // BGRA -> BGR
    cv::Mat bgra(h, w, CV_8UC4, pixels.data());
    cv::Mat bgr;
    cv::cvtColor(bgra, bgr, cv::COLOR_BGRA2BGR);
    return bgr;
}

// ============================================================
// 椭圆掩膜 (小地图为圆形)
// ============================================================

cv::Mat SiftTracker::makeEllipseMask(int w, int h) {
    cv::Mat mask = cv::Mat::zeros(h, w, CV_8UC1);
    cv::Point center(w / 2, h / 2);
    cv::Size axes(int(w * 0.98 / 2), int(h * 0.98 / 2));
    cv::ellipse(mask, center, axes, 0, 0, 360, cv::Scalar(255), -1);
    // 挖掉中心 (角色箭头区域)
    int centerR = int(std::min(w, h) * 0.17 / 2);
    if (centerR > 0)
        cv::circle(mask, center, centerR, cv::Scalar(0), -1);
    return mask;
}

// ============================================================
// 预处理小地图
// ============================================================

cv::Mat SiftTracker::preprocessQuery(const cv::Mat& rawBgr) {
    cv::Mat gray;
    cv::cvtColor(rawBgr, gray, cv::COLOR_BGR2GRAY);

    // CLAHE 对比度增强
    cv::Mat enhanced;
    m_clahe->apply(gray, enhanced);

    // 降采样 (限制长边)
    if (m_queryMaxEdge > 0) {
        int maxDim = std::max(enhanced.cols, enhanced.rows);
        if (maxDim > m_queryMaxEdge) {
            double scale = (double)m_queryMaxEdge / maxDim;
            cv::Mat resized;
            cv::resize(enhanced, resized, cv::Size(), scale, scale, cv::INTER_AREA);
            return resized;
        }
    }
    return enhanced;
}

// ============================================================
// 黑屏检测 (传送)
// ============================================================

bool SiftTracker::isBlackout(const cv::Mat& gray) {
    cv::Scalar mean, stddev;
    cv::meanStdDev(gray, mean, stddev);
    double brightRatio = (double)cv::countNonZero(gray > 20) / (gray.rows * gray.cols);
    return mean[0] < 8.0 && stddev[0] < 8.0 && brightRatio < 0.012;
}

// ============================================================
// 锚点缓存 (二进制格式)
// ============================================================

static const unsigned int SIFT_MAGIC = 0x53494654; // "SIFT"

bool SiftTracker::saveAnchors(const std::string& path) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wpath(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);

    FILE* fp = _wfopen(wpath.c_str(), L"wb");
    if (!fp) return false;

    unsigned int magic = SIFT_MAGIC;
    int nkp = (int)m_mapKp.size();
    int ndes = m_mapDes.cols; // 128 for SIFT

    fwrite(&magic, 4, 1, fp);
    fwrite(&m_mapW, 4, 1, fp);
    fwrite(&m_mapH, 4, 1, fp);
    fwrite(&nkp, 4, 1, fp);
    fwrite(&ndes, 4, 1, fp);
    fwrite(&m_mapNFeatures, 4, 1, fp);

    // 写入 keypoints: x, y, size, angle, response, octave, class_id
    for (int i = 0; i < nkp; i++) {
        float buf[7] = {
            m_mapKp[i].pt.x, m_mapKp[i].pt.y,
            m_mapKp[i].size, m_mapKp[i].angle,
            m_mapKp[i].response,
            (float)m_mapKp[i].octave,
            (float)m_mapKp[i].class_id
        };
        fwrite(buf, sizeof(float), 7, fp);
    }

    // 写入描述子
    if (nkp > 0 && ndes > 0) {
        fwrite(m_mapDes.data, 1, nkp * ndes * sizeof(float), fp);
    }

    fclose(fp);
    return true;
}

bool SiftTracker::loadAnchors(const std::string& path) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wpath(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);

    FILE* fp = _wfopen(wpath.c_str(), L"rb");
    if (!fp) return false;

    unsigned int magic = 0;
    int nkp = 0, ndes = 0;
    fread(&magic, 4, 1, fp);
    if (magic != SIFT_MAGIC) { fclose(fp); return false; }

    fread(&m_mapW, 4, 1, fp);
    fread(&m_mapH, 4, 1, fp);
    fread(&nkp, 4, 1, fp);
    fread(&ndes, 4, 1, fp);
    int savedNFeatures = 0;
    fread(&savedNFeatures, 4, 1, fp);

    if (nkp <= 0 || ndes <= 0) { fclose(fp); return false; }

    m_mapKp.resize(nkp);
    for (int i = 0; i < nkp; i++) {
        float buf[7];
        fread(buf, sizeof(float), 7, fp);
        m_mapKp[i].pt.x = buf[0];
        m_mapKp[i].pt.y = buf[1];
        m_mapKp[i].size = buf[2];
        m_mapKp[i].angle = buf[3];
        m_mapKp[i].response = buf[4];
        m_mapKp[i].octave = (int)buf[5];
        m_mapKp[i].class_id = (int)buf[6];
    }

    m_mapDes.create(nkp, ndes, CV_32F);
    fread(m_mapDes.data, 1, nkp * ndes * sizeof(float), fp);

    fclose(fp);

    // 构建坐标矩阵
    m_kpXy.create(nkp, 2, CV_32F);
    for (int i = 0; i < nkp; i++) {
        m_kpXy.at<float>(i, 0) = m_mapKp[i].pt.x;
        m_kpXy.at<float>(i, 1) = m_mapKp[i].pt.y;
    }

    return true;
}

// ============================================================
// 初始化: 加载地图 + 提取/缓存锚点
// ============================================================

bool SiftTracker::loadOrBuildAnchors(const std::string& mapPath,
                                      const std::string& anchorsPath,
                                      int nFeatures) {
    m_mapNFeatures = nFeatures;

    // 尝试加载缓存
    if (loadAnchors(anchorsPath)) {
        // 加载地图图片 (用于掩膜检查)
        ImageData mapImg = LoadPNG(mapPath);
        if (mapImg.width > 0) {
            m_mapImage = imageDataToGray(mapImg);
            m_mapW = m_mapImage.cols;
            m_mapH = m_mapImage.rows;
        } else {
            m_mapImage = cv::Mat(m_mapH, m_mapW, CV_8UC1, cv::Scalar(255));
        }
        return true;
    }

    // 缓存不存在，从地图图片提取
    ImageData mapImg = LoadPNG(mapPath);
    if (mapImg.width <= 0) return false;
    m_mapW = mapImg.width;
    m_mapH = mapImg.height;

    // 生成掩膜 (排除透明/边缘区域)
    cv::Mat srcImg = imageDataToBgra(mapImg);
    m_mapImage = imageDataToGray(mapImg);

    cv::Mat mask;
    // 检查 alpha 通道
    {
        std::vector<cv::Mat> ch;
        cv::split(srcImg, ch);
        if (ch.size() == 4) {
            mask = ch[3]; // alpha channel (BGRA中的A)
            cv::threshold(mask, mask, 16, 255, cv::THRESH_BINARY);
            cv::erode(mask, mask, cv::Mat(), cv::Point(-1, -1), 2);
        }
    }

    // CLAHE 增强
    cv::Mat enhanced;
    m_clahe->apply(m_mapImage, enhanced);

    // SIFT 提取
    auto detector = cv::SIFT::create(nFeatures);
    detector->detectAndCompute(enhanced, mask, m_mapKp, m_mapDes);

    if (m_mapKp.empty()) return false;

    // 构建坐标矩阵
    m_kpXy.create((int)m_mapKp.size(), 2, CV_32F);
    for (int i = 0; i < (int)m_mapKp.size(); i++) {
        m_kpXy.at<float>(i, 0) = m_mapKp[i].pt.x;
        m_kpXy.at<float>(i, 1) = m_mapKp[i].pt.y;
    }

    // 保存缓存
    saveAnchors(anchorsPath);

    return true;
}

bool SiftTracker::init(const std::string& mapPath,
                        const std::string& anchorsPath,
                        int mapNFeatures) {
    if (!loadOrBuildAnchors(mapPath, anchorsPath, mapNFeatures))
        return false;

    // 创建查询检测器
    m_queryDetector = cv::SIFT::create(m_queryNFeatures);
    m_mapDetector = cv::SIFT::create(m_mapNFeatures);

    // 创建匹配器
    cv::Ptr<cv::flann::IndexParams> indexParams =
        cv::makePtr<cv::flann::KDTreeIndexParams>(5);
    cv::Ptr<cv::flann::SearchParams> searchParams =
        cv::makePtr<cv::flann::SearchParams>(m_flannChecks);
    m_flannMatcher = cv::makePtr<cv::FlannBasedMatcher>(indexParams, searchParams);
    m_bfMatcher = cv::makePtr<cv::BFMatcher>(cv::NORM_L2);

    m_initialized = true;
    return true;
}

// ============================================================
// 单应矩阵计算 + 坐标提取
// ============================================================

bool SiftTracker::tryHomography(const std::vector<cv::KeyPoint>& queryKp,
                                 const cv::Mat& queryDes,
                                 const std::vector<cv::KeyPoint>& trainKp,
                                 const cv::Mat& trainDes,
                                 float queryCenterX, float queryCenterY,
                                 float& outX, float& outY, int& inlierCount) {
    if (queryDes.empty() || trainDes.empty()) return false;
    if (queryDes.rows < m_minMatchCount || trainDes.rows < 2) return false;

    // kNN 匹配 (k=2)
    std::vector<std::vector<cv::DMatch>> knnMatches;
    bool useBf = (int)trainDes.rows < m_bfBelow;
    try {
        if (useBf)
            m_bfMatcher->knnMatch(queryDes, trainDes, knnMatches, 2);
        else
            m_flannMatcher->knnMatch(queryDes, trainDes, knnMatches, 2);
    } catch (...) {
        return false;
    }

    // Lowe's ratio test
    std::vector<cv::DMatch> goodMatches;
    for (const auto& m : knnMatches) {
        if (m.size() >= 2 && m[0].distance < m_matchRatio * m[1].distance) {
            goodMatches.push_back(m[0]);
        }
    }

    if ((int)goodMatches.size() < m_minMatchCount) return false;

    // 提取匹配点对
    std::vector<cv::Point2f> ptsQuery, ptsTrain;
    for (const auto& m : goodMatches) {
        ptsQuery.push_back(queryKp[m.queryIdx].pt);
        ptsTrain.push_back(trainKp[m.trainIdx].pt);
    }

    // RANSAC 单应矩阵
    cv::Mat inlierMask;
    cv::Mat H = cv::findHomography(ptsQuery, ptsTrain, cv::RANSAC,
                                    m_ransacThreshold, inlierMask);
    if (H.empty()) return false;

    // 统计内点
    inlierCount = cv::countNonZero(inlierMask);
    if (inlierCount < 5) return false;

    // 将查询图中心通过单应矩阵映射到大图坐标
    std::vector<cv::Point2f> center = {
        cv::Point2f(queryCenterX, queryCenterY)
    };
    std::vector<cv::Point2f> mapped;
    cv::perspectiveTransform(center, mapped, H);

    outX = mapped[0].x;
    outY = mapped[0].y;

    return true;
}

// ============================================================
// 局部搜索 SIFT 匹配
// ============================================================

bool SiftTracker::matchSiftLocal(const cv::Mat& queryGray, float& outX,
                                  float& outY, int& matchCount) {
    if (m_lastX < 0 || m_lastY < 0) return false;

    // 确定搜索范围
    int radius = m_localSearchRadius + m_lostFrames * 28;
    radius = std::min(radius, 760);
    float cx = m_lastX, cy = m_lastY;

    // 筛选范围内的锚点
    std::vector<int> indices;
    float xMin = cx - radius, xMax = cx + radius;
    float yMin = cy - radius, yMax = cy + radius;

    for (int i = 0; i < m_kpXy.rows; i++) {
        float px = m_kpXy.at<float>(i, 0);
        float py = m_kpXy.at<float>(i, 1);
        if (px >= xMin && px <= xMax && py >= yMin && py <= yMax) {
            indices.push_back(i);
        }
    }

    if ((int)indices.size() < 500) {
        // 锚点太少，退回全图
        return false;
    }

    // 子采样 (限制最大锚点数)
    if ((int)indices.size() > 12000) {
        static std::mt19937 rng(42);
        std::shuffle(indices.begin(), indices.end(), rng);
        indices.resize(12000);
    }

    // 构建子集
    std::vector<cv::KeyPoint> subKp;
    cv::Mat subDes;
    for (int idx : indices) {
        subKp.push_back(m_mapKp[idx]);
    }
    // 描述子子集提取
    cv::Mat rowIndices(1, (int)indices.size(), CV_32S);
    for (int i = 0; i < (int)indices.size(); i++) {
        rowIndices.at<int>(0, i) = indices[i];
    }
    subDes.create((int)indices.size(), m_mapDes.cols, m_mapDes.type());
    for (int i = 0; i < (int)indices.size(); i++) {
        m_mapDes.row(indices[i]).copyTo(subDes.row(i));
    }

    // 提取查询特征
    std::vector<cv::KeyPoint> queryKp;
    cv::Mat queryDes;
    cv::Mat ellipseMask = makeEllipseMask(queryGray.cols, queryGray.rows);
    m_queryDetector->detectAndCompute(queryGray, ellipseMask, queryKp, queryDes);

    if (queryKp.empty() || queryDes.empty()) return false;

    // 匹配
    float qcx = queryGray.cols / 2.0f;
    float qcy = queryGray.rows / 2.0f;
    int inliers = 0;
    if (!tryHomography(queryKp, queryDes, subKp, subDes, qcx, qcy,
                        outX, outY, inliers))
        return false;

    // 验证: 跳跃距离检查
    float jumpRadius = 170.0f + m_lostFrames * 36.0f;
    float dx = outX - m_lastX, dy = outY - m_lastY;
    if (std::sqrt(dx * dx + dy * dy) > jumpRadius) return false;

    matchCount = inliers;
    return true;
}

// ============================================================
// 全图 SIFT 匹配
// ============================================================

bool SiftTracker::matchSiftFull(const cv::Mat& queryGray, float& outX,
                                 float& outY, int& matchCount) {
    // 提取查询特征
    std::vector<cv::KeyPoint> queryKp;
    cv::Mat queryDes;
    cv::Mat ellipseMask = makeEllipseMask(queryGray.cols, queryGray.rows);
    m_queryDetector->detectAndCompute(queryGray, ellipseMask, queryKp, queryDes);

    if (queryKp.empty() || queryDes.empty()) return false;

    float qcx = queryGray.cols / 2.0f;
    float qcy = queryGray.rows / 2.0f;
    int inliers = 0;

    // 全图匹配要求更多匹配点
    int savedMinMatch = m_minMatchCount;
    m_minMatchCount = savedMinMatch + 5; // 重定位时更严格

    bool ok = tryHomography(queryKp, queryDes, m_mapKp, m_mapDes,
                             qcx, qcy, outX, outY, inliers);

    m_minMatchCount = savedMinMatch;

    if (!ok) return false;

    // 检查坐标在地图范围内
    if (outX < 0 || outX >= m_mapW || outY < 0 || outY >= m_mapH)
        return false;

    matchCount = inliers;
    return true;
}

// ============================================================
// 主追踪函数
// ============================================================

bool SiftTracker::trackFrame(int screenX, int screenY,
                              int screenW, int screenH,
                              SiftTrackResult& result) {
    if (!m_initialized) return false;

    result = {};

    // 1. 截屏
    cv::Mat bgr = captureScreenRegion(screenX, screenY, screenW, screenH);
    if (bgr.empty()) return false;

    // 2. 灰度 + 黑屏检测
    cv::Mat gray;
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);

    if (isBlackout(gray)) {
        m_blackoutFrames++;
        if (m_blackoutFrames >= 2) {
            m_teleportPending = true;
        }
        // 黑屏中不匹配，返回惯性位置
        if (m_lastX >= 0) {
            result.tracked = true;
            result.mapX = m_lastX;
            result.mapY = m_lastY;
            result.inertial = true;
        }
        return result.tracked;
    }

    // 黑屏结束，触发全局重定位
    bool forceFullmap = false;
    if (m_teleportPending && m_blackoutFrames > 0) {
        forceFullmap = true;
        m_teleportPending = false;
    }
    m_blackoutFrames = 0;

    // 3. 预处理
    cv::Mat queryGray = preprocessQuery(bgr);

    // 4. SIFT 匹配
    float outX = 0, outY = 0;
    int matchCount = 0;
    bool matched = false;

    bool useLocal = (m_lastX >= 0 && m_lastY >= 0 &&
                     m_lostFrames < m_forceRelocAfterLost && !forceFullmap);

    if (useLocal) {
        matched = matchSiftLocal(queryGray, outX, outY, matchCount);
    }

    if (!matched) {
        matched = matchSiftFull(queryGray, outX, outY, matchCount);
    }

    if (matched) {
        m_lastX = outX;
        m_lastY = outY;
        m_lostFrames = 0;
        result.tracked = true;
        result.mapX = outX;
        result.mapY = outY;
        result.matchCount = matchCount;
        return true;
    }

    // 5. 匹配失败 - 惯性保持
    m_lostFrames++;
    if (m_lastX >= 0 && m_lostFrames < 50) {
        result.tracked = true;
        result.mapX = m_lastX;
        result.mapY = m_lastY;
        result.inertial = true;
        return true;
    }

    // 超过最大丢失帧数，清空位置
    if (m_lostFrames >= 45) {
        m_lastX = -1;
        m_lastY = -1;
    }

    return false;
}

// ============================================================
// 重置
// ============================================================

void SiftTracker::reset() {
    m_lastX = -1;
    m_lastY = -1;
    m_lostFrames = 0;
    m_teleportPending = false;
    m_blackoutFrames = 0;
}
