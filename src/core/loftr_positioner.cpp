#include "loftr_positioner.h"
#include "image_match.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <onnxruntime_c_api.h>

#include <opencv2/imgproc.hpp>
#include <opencv2/calib3d.hpp>
#include <cmath>
#include <algorithm>
#include <mutex>
#include <vector>

// ============================================================
// ONNX Runtime 动态加载 (复用 yolo_detect.cpp 的模式)
// ============================================================

typedef const OrtApiBase* (*OrtGetApiBaseFunc)();
static OrtGetApiBaseFunc s_loftrOrtGetApiBase = nullptr;
static HMODULE s_loftrOnnxModule = nullptr;
static bool s_loftrOnnxLoaded = false;

static const OrtApi* GetLoftrApi() {
    if (!s_loftrOrtGetApiBase || !s_loftrOnnxLoaded) return nullptr;
    const OrtApiBase* base = s_loftrOrtGetApiBase();
    if (!base) return nullptr;
    return base->GetApi(ORT_API_VERSION);
}

static bool LoadLoftrOnnxRuntime() {
    if (s_loftrOnnxLoaded) return true;

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir(exePath);
    size_t pos = exeDir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);

    // 尝试 GPU 版
    std::wstring gpuPath = exeDir + L"onnxruntime_gpu.dll";
    s_loftrOnnxModule = LoadLibraryW(gpuPath.c_str());

    // 回退 CPU 版
    if (!s_loftrOnnxModule) {
        std::wstring cpuPath = exeDir + L"onnxruntime.dll";
        s_loftrOnnxModule = LoadLibraryW(cpuPath.c_str());
    }

    if (!s_loftrOnnxModule) return false;

    s_loftrOrtGetApiBase = (OrtGetApiBaseFunc)GetProcAddress(s_loftrOnnxModule, "OrtGetApiBase");
    if (!s_loftrOrtGetApiBase) {
        FreeLibrary(s_loftrOnnxModule);
        s_loftrOnnxModule = nullptr;
        return false;
    }

    s_loftrOnnxLoaded = true;
    return true;
}

static std::wstring Utf8ToWideLoftr(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 0) return L"";
    std::wstring ws(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &ws[0], len);
    return ws;
}

static std::mutex s_loftrMutex;

// ============================================================
// 构造/析构
// ============================================================

LoFtrPositioner::LoFtrPositioner() = default;

LoFtrPositioner::~LoFtrPositioner() { release(); }

void LoFtrPositioner::release()
{
    const OrtApi* api = GetLoftrApi();
    if (api) {
        if (m_session) { api->ReleaseSession(m_session); m_session = nullptr; }
        if (m_env) { api->ReleaseEnv(m_env); m_env = nullptr; }
        if (m_memInfo) { api->ReleaseMemoryInfo(m_memInfo); m_memInfo = nullptr; }
    }
    free(m_inputName0); m_inputName0 = nullptr;
    free(m_inputName1); m_inputName1 = nullptr;
    free(m_outputNameK0); m_outputNameK0 = nullptr;
    free(m_outputNameK1); m_outputNameK1 = nullptr;
    free(m_outputNameConf); m_outputNameConf = nullptr;
    m_loaded = false;
}

// ============================================================
// 加载模型
// ============================================================

bool LoFtrPositioner::loadModel(const std::string& modelPath)
{
    std::lock_guard<std::mutex> lock(s_loftrMutex);
    release();

    if (!LoadLoftrOnnxRuntime()) {
        OutputDebugStringA("LoFtrPositioner: Failed to load onnxruntime\n");
        return false;
    }

    const OrtApi* api = GetLoftrApi();
    if (!api) return false;

    // 创建环境
    OrtStatus* st = api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "LoFTR", &m_env);
    if (st) { api->ReleaseStatus(st); return false; }

    // 创建 session options
    OrtSessionOptions* opts = nullptr;
    st = api->CreateSessionOptions(&opts);
    if (st) { api->ReleaseStatus(st); return false; }
    api->SetIntraOpNumThreads(opts, 2);

    // 创建 session
    std::wstring wPath = Utf8ToWideLoftr(modelPath);
    st = api->CreateSession(m_env, wPath.c_str(), opts, &m_session);
    api->ReleaseSessionOptions(opts);
    if (st) {
        api->ReleaseStatus(st);
        OutputDebugStringA("LoFtrPositioner: Failed to create session\n");
        return false;
    }

    // 获取输入输出名称
    size_t inputCount = 0, outputCount = 0;
    api->SessionGetInputCount(m_session, &inputCount);
    api->SessionGetOutputCount(m_session, &outputCount);

    OrtAllocator* allocator = nullptr;
    api->GetAllocatorWithDefaultOptions(&allocator);

    if (inputCount >= 2) {
        char* name0 = nullptr;
        char* name1 = nullptr;
        api->SessionGetInputName(m_session, 0, allocator, &name0);
        api->SessionGetInputName(m_session, 1, allocator, &name1);
        m_inputName0 = name0 ? _strdup(name0) : nullptr;
        m_inputName1 = name1 ? _strdup(name1) : nullptr;
        if (name0) allocator->Free(allocator, name0);
        if (name1) allocator->Free(allocator, name1);
    }

    if (outputCount >= 3) {
        char* k0 = nullptr;
        char* k1 = nullptr;
        char* conf = nullptr;
        api->SessionGetOutputName(m_session, 0, allocator, &k0);
        api->SessionGetOutputName(m_session, 1, allocator, &k1);
        api->SessionGetOutputName(m_session, 2, allocator, &conf);
        m_outputNameK0 = k0 ? _strdup(k0) : nullptr;
        m_outputNameK1 = k1 ? _strdup(k1) : nullptr;
        m_outputNameConf = conf ? _strdup(conf) : nullptr;
        if (k0) allocator->Free(allocator, k0);
        if (k1) allocator->Free(allocator, k1);
        if (conf) allocator->Free(allocator, conf);
    }

    // 创建内存信息
    st = api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &m_memInfo);
    if (st) { api->ReleaseStatus(st); return false; }

    m_loaded = true;
    OutputDebugStringA(("LoFtrPositioner: Model loaded: " + modelPath + "\n").c_str());
    return true;
}

// ============================================================
// 加载大地图
// ============================================================

bool LoFtrPositioner::loadMap(const std::string& mapImagePath)
{
    ImageData imgData = LoadPNG(mapImagePath);
    if (imgData.width <= 0 || imgData.height <= 0) return false;

    cv::Mat rgba(imgData.height, imgData.width, CV_8UC4, (void*)imgData.pixels.data());
    cv::cvtColor(rgba, m_mapBGR, cv::COLOR_BGRA2BGR);
    cv::cvtColor(m_mapBGR, m_mapGray, cv::COLOR_BGR2GRAY);
    m_mapW = m_mapBGR.cols;
    m_mapH = m_mapBGR.rows;
    return true;
}

void LoFtrPositioner::setMap(const cv::Mat& mapImageBGR)
{
    m_mapBGR = mapImageBGR.clone();
    if (mapImageBGR.channels() == 3)
        cv::cvtColor(m_mapBGR, m_mapGray, cv::COLOR_BGR2GRAY);
    else
        m_mapGray = m_mapBGR.clone();
    m_mapW = m_mapBGR.cols;
    m_mapH = m_mapBGR.rows;
    m_hasPosition = false;
}

void LoFtrPositioner::initPosition(float x, float y)
{
    m_lastX = x;
    m_lastY = y;
    m_hasPosition = true;
}

// ============================================================
// 预处理: BGR→灰度→resize(8倍数)→/255→float32
// ============================================================

cv::Mat LoFtrPositioner::preprocess(const cv::Mat& imgBGR)
{
    cv::Mat gray;
    if (imgBGR.channels() == 3)
        cv::cvtColor(imgBGR, gray, cv::COLOR_BGR2GRAY);
    else
        gray = imgBGR.clone();

    // resize 到8的倍数
    int h = gray.rows, w = gray.cols;
    int newH = h - (h % 8);
    int newW = w - (w % 8);
    if (newH != h || newW != w)
        cv::resize(gray, gray, cv::Size(newW, newH));

    return gray;
}

// ============================================================
// 环形遮罩
// ============================================================

cv::Mat LoFtrPositioner::makeDonutMask(int h, int w)
{
    cv::Mat mask = cv::Mat::zeros(h, w, CV_8UC1);
    int cx = w / 2, cy = h / 2;
    int outerR = std::min(cx, cy);
    int innerR = 15;
    cv::circle(mask, cv::Point(cx, cy), outerR, 255, -1);
    cv::circle(mask, cv::Point(cx, cy), innerR, 0, -1);
    return mask;
}

// ============================================================
// 核心匹配
// ============================================================

bool LoFtrPositioner::match(const cv::Mat& minimapBGR, float& outX, float& outY, int& outInliers)
{
    outX = outY = 0;
    outInliers = 0;

    if (!m_loaded || minimapBGR.empty() || m_mapBGR.empty()) return false;
    if (!m_hasPosition) return false;

    const OrtApi* api = GetLoftrApi();
    if (!api || !m_session) return false;

    // 1. 缩放小地图到基准尺寸 (174px)
    cv::Mat mini = minimapBGR.clone();
    int h = mini.rows, w = mini.cols;
    int maxEdge = std::max(h, w);
    if (maxEdge != m_refSize) {
        float scale = static_cast<float>(m_refSize) / maxEdge;
        int newW = static_cast<int>(w * scale);
        int newH = static_cast<int>(h * scale);
        cv::resize(mini, mini, cv::Size(newW, newH));
        h = newH;
        w = newW;
    }

    // 2. 环形遮罩
    cv::Mat donut = makeDonutMask(h, w);
    cv::Mat miniMasked;
    cv::bitwise_and(mini, mini, miniMasked, donut);

    // 3. 局部窗口裁剪
    int lx = static_cast<int>(m_lastX);
    int ly = static_cast<int>(m_lastY);
    int half = m_localWindowSize / 2;
    int x1 = std::max(0, lx - half);
    int y1 = std::max(0, ly - half);
    int x2 = std::min(m_mapW, lx + half);
    int y2 = std::min(m_mapH, ly + half);

    cv::Mat local = m_mapBGR(cv::Range(y1, y2), cv::Range(x1, x2));
    if (local.empty()) return false;

    // 4. 预处理
    cv::Mat miniGray = preprocess(miniMasked);
    cv::Mat localGray = preprocess(local);

    int mh = miniGray.rows, mw = miniGray.cols;
    int lh = localGray.rows, lw = localGray.cols;

    // 5. 构造输入 tensor: [1, 1, H, W] float32, /255.0
    std::vector<float> miniData(mh * mw);
    std::vector<float> localData(lh * lw);

    for (int r = 0; r < mh; r++) {
        const uchar* row = miniGray.ptr<uchar>(r);
        for (int c = 0; c < mw; c++) {
            miniData[r * mw + c] = row[c] / 255.0f;
        }
    }
    for (int r = 0; r < lh; r++) {
        const uchar* row = localGray.ptr<uchar>(r);
        for (int c = 0; c < lw; c++) {
            localData[r * lw + c] = row[c] / 255.0f;
        }
    }

    // 创建输入 tensors
    int64_t miniShape[] = {1, 1, mh, mw};
    int64_t localShape[] = {1, 1, lh, lw};

    OrtValue* input0 = nullptr;
    OrtValue* input1 = nullptr;
    OrtStatus* st = api->CreateTensorWithDataAsOrtValue(
        m_memInfo, miniData.data(), miniData.size() * sizeof(float),
        miniShape, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &input0);
    if (st) { api->ReleaseStatus(st); return false; }

    st = api->CreateTensorWithDataAsOrtValue(
        m_memInfo, localData.data(), localData.size() * sizeof(float),
        localShape, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &input1);
    if (st) { api->ReleaseStatus(st); api->ReleaseValue(input0); return false; }

    // 6. 推理
    const char* inputNames[] = {m_inputName0, m_inputName1};
    const OrtValue* inputs[] = {input0, input1};

    // 获取输出名称数组
    size_t outputCount = 0;
    api->SessionGetOutputCount(m_session, &outputCount);
    std::vector<const char*> outputNames(outputCount);
    OrtAllocator* alloc = nullptr;
    api->GetAllocatorWithDefaultOptions(&alloc);
    for (size_t i = 0; i < outputCount; i++) {
        char* name = nullptr;
        api->SessionGetOutputName(m_session, i, alloc, &name);
        outputNames[i] = name;  // 临时, 不释放
    }

    std::vector<OrtValue*> outputs(outputCount, nullptr);
    st = api->Run(m_session, nullptr, inputNames, inputs, 2,
                  outputNames.data(), outputCount, outputs.data());

    // 释放输出名称
    for (size_t i = 0; i < outputCount; i++) {
        if (outputNames[i]) alloc->Free(alloc, (void*)outputNames[i]);
    }

    api->ReleaseValue(input0);
    api->ReleaseValue(input1);

    if (st) {
        api->ReleaseStatus(st);
        for (auto& o : outputs) if (o) api->ReleaseValue(o);
        return false;
    }

    // 7. 解析输出: keypoints0[N,2], keypoints1[N,2], confidence[N]
    if (outputCount < 3 || !outputs[0] || !outputs[1] || !outputs[2]) {
        for (auto& o : outputs) if (o) api->ReleaseValue(o);
        return false;
    }

    float* kp0Data = nullptr;
    float* kp1Data = nullptr;
    float* confData = nullptr;
    api->GetTensorMutableData(outputs[0], (void**)&kp0Data);
    api->GetTensorMutableData(outputs[1], (void**)&kp1Data);
    api->GetTensorMutableData(outputs[2], (void**)&confData);

    // 获取 keypoints 形状
    OrtTensorTypeAndShapeInfo* info0 = nullptr;
    api->GetTensorTypeAndShape(outputs[0], &info0);
    size_t dimCount = 0;
    api->GetDimensionsCount(info0, &dimCount);
    std::vector<int64_t> dims(dimCount);
    api->GetDimensions(info0, dims.data(), dimCount);
    api->ReleaseTensorTypeAndShapeInfo(info0);

    int64_t numMatches = (dimCount >= 2) ? dims[0] : 0;

    // 8. 过滤低置信度匹配
    std::vector<cv::Point2f> srcPts, dstPts;
    for (int64_t i = 0; i < numMatches; i++) {
        if (confData[i] <= m_confidenceThreshold) continue;
        srcPts.emplace_back(kp0Data[i * 2], kp0Data[i * 2 + 1]);
        dstPts.emplace_back(kp1Data[i * 2], kp1Data[i * 2 + 1]);
    }

    for (auto& o : outputs) if (o) api->ReleaseValue(o);

    if (srcPts.size() < 4) return false;

    // 9. RANSAC 单应矩阵
    cv::Mat inlierMask;
    cv::Mat H = cv::findHomography(srcPts, dstPts, cv::RANSAC, 5.0, inlierMask);
    if (H.empty()) return false;

    // 统计内点
    int inliers = 0;
    if (!inlierMask.empty()) {
        for (int i = 0; i < inlierMask.rows; i++) {
            if (inlierMask.at<uchar>(i)) inliers++;
        }
    }

    float inlierRatio = static_cast<float>(inliers) / static_cast<float>(srcPts.size());
    if (inlierRatio < m_minInlierRatio) return false;

    // 10. 透视变换中心点 → 大地图坐标
    std::vector<cv::Point2f> center = {{mw / 2.0f, mh / 2.0f}};
    std::vector<cv::Point2f> mapped;
    cv::perspectiveTransform(center, mapped, H);

    outX = mapped[0].x + x1;  // 加局部窗口偏移
    outY = mapped[0].y + y1;
    outInliers = inliers;

    // 跳变过滤: 突然跳太远 → 拒绝 (防止误匹配)
    if (m_hasPosition) {
        float jump = std::hypot(outX - m_lastX, outY - m_lastY);
        float maxJump = 500.0f;  // 允许较大跳变(战斗后传送)
        if (jump > maxJump) {
            // 跳太远，拒绝这个结果
            outX = m_lastX;
            outY = m_lastY;
            return false;
        }
    }

    // 更新位置
    m_lastX = outX;
    m_lastY = outY;

    return true;
}
