#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <mutex>

// 动态加载 onnxruntime.dll，不静态链接
#include <onnxruntime_c_api.h>

#include "yolo_detect.h"
#include "config.h"
#include "aes_crypto.h"

// 函数指针类型定义
typedef const OrtApiBase* (*OrtGetApiBaseFunc)();
typedef const OrtApi* (*OrtGetApiFunc)(uint32_t version);

static OrtGetApiBaseFunc g_OrtGetApiBase = nullptr;
static HMODULE g_hOnnxRuntime = nullptr;
static bool g_onnxLoaded = false;
static bool g_isGpuDll = false;  // 当前加载的是否GPU版DLL

static OrtEnv*        g_env       = nullptr;
static OrtSession*    g_session   = nullptr;
static OrtMemoryInfo* g_memInfo   = nullptr;
static std::vector<std::string> g_classNames;
static bool           g_loaded    = false;
static int            g_imgSize   = 960;

static const char*    g_inputName  = nullptr;
static const char*    g_outputName = nullptr;
static char*          g_inputNameAlloc  = nullptr;
static char*          g_outputNameAlloc = nullptr;

static std::vector<float> g_inputTensor;
static int g_numClasses = 0;
static int g_numAnchors = 0;

static std::recursive_mutex g_yoloMutex;

static const OrtApi* GetApi() {
    if (!g_OrtGetApiBase || !g_onnxLoaded) return nullptr;
    const OrtApiBase* base = g_OrtGetApiBase();
    if (!base) return nullptr;
    return base->GetApi(ORT_API_VERSION);
}

static void ORT_CHECK(OrtStatus* st, const char* msg) {
    if (st) {
        const OrtApi* api = GetApi();
        if (api) {
            const char* err = api->GetErrorMessage(st);
            char buf[512];
            snprintf(buf, sizeof(buf), "ONNX Runtime error in %s: %s\n", msg, err);
            OutputDebugStringA(buf);
            api->ReleaseStatus(st);
        }
    }
}

static bool LoadOnnxRuntime(bool useGpu) {
    if (g_onnxLoaded) return true;

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir(exePath);
    size_t pos = exeDir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) exeDir = exeDir.substr(0, pos + 1);

    // GPU模式: 优先加载 onnxruntime_gpu.dll，失败则降级CPU版
    if (useGpu) {
        std::wstring gpuPath = exeDir + L"onnxruntime_gpu.dll";
        g_hOnnxRuntime = LoadLibraryW(gpuPath.c_str());
        if (g_hOnnxRuntime) {
            g_isGpuDll = true;
            OutputDebugStringA("LoadOnnxRuntime: Loaded onnxruntime_gpu.dll\n");
        } else {
            OutputDebugStringA("LoadOnnxRuntime: onnxruntime_gpu.dll not found, fallback to CPU\n");
        }
    }

    // CPU版（默认或GPU降级）
    if (!g_hOnnxRuntime) {
        std::wstring cpuPath = exeDir + L"onnxruntime.dll";
        g_hOnnxRuntime = LoadLibraryW(cpuPath.c_str());
        g_isGpuDll = false;
        if (!g_hOnnxRuntime) {
            OutputDebugStringA("LoadOnnxRuntime: Failed to load onnxruntime.dll\n");
            return false;
        }
    }

    g_OrtGetApiBase = (OrtGetApiBaseFunc)GetProcAddress(g_hOnnxRuntime, "OrtGetApiBase");
    if (!g_OrtGetApiBase) {
        OutputDebugStringA("LoadOnnxRuntime: Failed to find OrtGetApiBase\n");
        FreeLibrary(g_hOnnxRuntime);
        g_hOnnxRuntime = nullptr;
        g_isGpuDll = false;
        return false;
    }

    g_onnxLoaded = true;
    return true;
}

void UnloadOnnxRuntime() {
    if (g_hOnnxRuntime) {
        FreeLibrary(g_hOnnxRuntime);
        g_hOnnxRuntime = nullptr;
    }
    g_OrtGetApiBase = nullptr;
    g_onnxLoaded = false;
}

static std::vector<std::string> SplitLines(const std::string& s) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < s.size()) {
        size_t end = s.find('\n', start);
        if (end == std::string::npos) end = s.size();
        std::string line = s.substr(start, end - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) lines.push_back(line);
        start = end + 1;
    }
    return lines;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 0) return L"";
    std::wstring ws(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &ws[0], len);
    return ws;
}

static std::string g_loadedModelPath;

bool YoloLoadModel(const std::string& modelPath, const std::string& classesPath, bool useGpu) {
    std::lock_guard<std::recursive_mutex> lock(g_yoloMutex);
    YoloUnloadModel();
    g_loadedModelPath = modelPath;

    // 尝试加载 onnxruntime DLL（GPU优先，失败降级CPU）
    if (!LoadOnnxRuntime(useGpu)) {
        OutputDebugStringA("YoloLoadModel: onnxruntime.dll not found or failed to load\n");
        return false;
    }

    const OrtApi* api = GetApi();
    if (!api) {
        OutputDebugStringA("YoloLoadModel: ORT_API_VERSION mismatch\n");
        return false;
    }

    OrtStatus* st = nullptr;

    st = api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "YoloDetect", &g_env);
    if (st) { ORT_CHECK(st, "CreateEnv"); return false; }

    st = api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &g_memInfo);
    if (st) { ORT_CHECK(st, "CreateCpuMemoryInfo"); YoloUnloadModel(); return false; }

    OrtSessionOptions* sessionOpts = nullptr;
    st = api->CreateSessionOptions(&sessionOpts);
    if (st) { ORT_CHECK(st, "CreateSessionOptions"); YoloUnloadModel(); return false; }

    api->SetSessionGraphOptimizationLevel(sessionOpts, ORT_ENABLE_ALL);
    api->SetSessionExecutionMode(sessionOpts, ORT_SEQUENTIAL);
    api->SetIntraOpNumThreads(sessionOpts, 2);

    // GPU模式: 尝试追加CUDA EP，失败则自动降级CPU
    if (g_isGpuDll) {
        typedef OrtStatus* (*FnAppendCUDA)(OrtSessionOptions*, const void*);
        auto fnAppendCUDA = (FnAppendCUDA)GetProcAddress(g_hOnnxRuntime,
            "OrtSessionOptionsAppendExecutionProvider_CUDA");
        if (fnAppendCUDA) {
            // OrtCUDAProviderOptions 需要零初始化
            char cudaOpts[256] = {};
            OrtStatus* cudaSt = fnAppendCUDA(sessionOpts, cudaOpts);
            if (cudaSt) {
                const char* err = api->GetErrorMessage(cudaSt);
                char buf[512];
                snprintf(buf, sizeof(buf), "CUDA EP init failed: %s, fallback to CPU\n", err);
                OutputDebugStringA(buf);
                api->ReleaseStatus(cudaSt);
            } else {
                OutputDebugStringA("YoloLoadModel: Using GPU (CUDA)\n");
                api->SetIntraOpNumThreads(sessionOpts, 1);
            }
        } else {
            OutputDebugStringA("GPU DLL loaded but no CUDA EP function, using CPU\n");
        }
    }

    {
        bool isAism = (modelPath.size() >= 5 && modelPath.substr(modelPath.size() - 5) == ".aism");
        if (isAism && api->CreateSessionFromArray) {
            std::vector<unsigned char> decrypted;
            if (!DecryptModelToMemory(modelPath, decrypted)) {
                OutputDebugStringA("YoloLoadModel: decrypt failed\n");
                YoloUnloadModel();
                return false;
            }
            st = api->CreateSessionFromArray(g_env, decrypted.data(), decrypted.size(), sessionOpts, &g_session);
        } else {
            std::wstring wModelPath = Utf8ToWide(modelPath);
            st = api->CreateSession(g_env, wModelPath.c_str(), sessionOpts, &g_session);
        }
    }
    api->ReleaseSessionOptions(sessionOpts);
    if (st) { ORT_CHECK(st, "CreateSession"); YoloUnloadModel(); return false; }

    OrtAllocator* allocator = nullptr;
    api->GetAllocatorWithDefaultOptions(&allocator);

    st = api->SessionGetInputName(g_session, 0, allocator, &g_inputNameAlloc);
    if (st) { ORT_CHECK(st, "SessionGetInputName"); YoloUnloadModel(); return false; }
    g_inputName = g_inputNameAlloc;

    st = api->SessionGetOutputName(g_session, 0, allocator, &g_outputNameAlloc);
    if (st) { ORT_CHECK(st, "SessionGetOutputName"); YoloUnloadModel(); return false; }
    g_outputName = g_outputNameAlloc;

    {
        OrtTypeInfo* inputTypeInfo = nullptr;
        st = api->SessionGetInputTypeInfo(g_session, 0, &inputTypeInfo);
        if (st) { ORT_CHECK(st, "SessionGetInputTypeInfo"); YoloUnloadModel(); return false; }

        const OrtTensorTypeAndShapeInfo* inputShapeInfo = nullptr;
        api->CastTypeInfoToTensorInfo(inputTypeInfo, &inputShapeInfo);

        size_t numDims = 0;
        api->GetDimensionsCount(inputShapeInfo, &numDims);
        if (numDims == 4) {
            int64_t dims[4];
            api->GetDimensions(inputShapeInfo, dims, numDims);
            if (dims[2] > 0) g_imgSize = (int)dims[2];
        }
        api->ReleaseTypeInfo(inputTypeInfo);
    }

    {
        OrtTypeInfo* outputTypeInfo = nullptr;
        st = api->SessionGetOutputTypeInfo(g_session, 0, &outputTypeInfo);
        if (st) { ORT_CHECK(st, "SessionGetOutputTypeInfo"); YoloUnloadModel(); return false; }

        const OrtTensorTypeAndShapeInfo* outputShapeInfo = nullptr;
        api->CastTypeInfoToTensorInfo(outputTypeInfo, &outputShapeInfo);

        size_t numDims = 0;
        api->GetDimensionsCount(outputShapeInfo, &numDims);
        if (numDims >= 2) {
            int64_t dims[3] = {};
            api->GetDimensions(outputShapeInfo, dims, (numDims < 3) ? numDims : 3);
            g_numClasses = (numDims >= 2 && dims[1] > 4) ? (int)(dims[1] - 4) : 80;
            g_numAnchors = (numDims >= 2) ? (int)(dims[numDims - 1]) : 8400;
        }
        api->ReleaseTypeInfo(outputTypeInfo);
    }

    {
        std::string content = ReadFileContent(classesPath);
        if (content.empty()) {
            // No classes file: auto-generate generic names
            for (int ci = 0; ci < g_numClasses; ci++)
                g_classNames.push_back("class_" + std::to_string(ci));
        } else {
            g_classNames = SplitLines(content);
            if (!g_classNames.empty() && (int)g_classNames.size() < g_numClasses)
                g_numClasses = (int)g_classNames.size();
        }
    }

    g_inputTensor.resize(g_imgSize * g_imgSize * 3);
    g_loaded = true;

    {
        char buf[256];
        snprintf(buf, sizeof(buf), "YoloLoadModel: OK imgSize=%d numClasses=%d numAnchors=%d\n",
                 g_imgSize, g_numClasses, g_numAnchors);
        OutputDebugStringA(buf);
    }
    return true;
}

void YoloUnloadModel() {
    std::lock_guard<std::recursive_mutex> lock(g_yoloMutex);
    const OrtApi* api = GetApi();
    if (api) {
        if (g_inputNameAlloc)  { OrtAllocator* a = nullptr; api->GetAllocatorWithDefaultOptions(&a); if (a) api->AllocatorFree(a, g_inputNameAlloc); g_inputNameAlloc = nullptr; }
        if (g_outputNameAlloc) { OrtAllocator* a = nullptr; api->GetAllocatorWithDefaultOptions(&a); if (a) api->AllocatorFree(a, g_outputNameAlloc); g_outputNameAlloc = nullptr; }
        if (g_session)  { api->ReleaseSession(g_session); g_session = nullptr; }
        if (g_memInfo)  { api->ReleaseMemoryInfo(g_memInfo); g_memInfo = nullptr; }
        if (g_env)      { api->ReleaseEnv(g_env); g_env = nullptr; }
    }
    g_inputName = nullptr;
    g_outputName = nullptr;
    g_classNames.clear();
    g_loaded = false;
    g_loadedModelPath.clear();
    g_numClasses = 0;
    g_numAnchors = 0;

    // 释放 onnxruntime.dll
    UnloadOnnxRuntime();
}

bool YoloIsLoaded() {
    return g_loaded && g_session != nullptr;
}

std::string YoloGetLoadedModelPath() {
    return g_loadedModelPath;
}

std::vector<YoloBox> YoloDetect(
    const unsigned char* rgbaPixels,
    int width, int height,
    float confThreshold,
    float nmsThreshold)
{
    std::lock_guard<std::recursive_mutex> lock(g_yoloMutex);
    std::vector<YoloBox> results;
    if (!g_loaded || !g_session || rgbaPixels == nullptr) return results;

    const OrtApi* api = GetApi();
    if (!api) return results;

    int imgW = g_imgSize;
    int imgH = g_imgSize;

    float scaleX = (float)imgW / (float)width;
    float scaleY = (float)imgH / (float)height;
    float padX = 0.0f;
    float padY = 0.0f;

    {
        float scale = (scaleX < scaleY) ? scaleX : scaleY;
        scaleX = scale;
        scaleY = scale;
        padX = ((float)imgW - (float)width  * scale) * 0.5f;
        padY = ((float)imgH - (float)height * scale) * 0.5f;
    }

    float stdv = 1.0f / 255.0f;

    for (int y = 0; y < imgH; y++) {
        for (int x = 0; x < imgW; x++) {
            float srcX = ((float)x - padX) / scaleX;
            float srcY = ((float)y - padY) / scaleY;

            int x0 = (int)srcX;
            int y0 = (int)srcY;

            x0 = (x0 < 0) ? 0 : (x0 >= width ? width - 1 : x0);
            y0 = (y0 < 0) ? 0 : (y0 >= height ? height - 1 : y0);
            int x1 = (x0 + 1 >= width) ? width - 1 : x0 + 1;
            int y1 = (y0 + 1 >= height) ? height - 1 : y0 + 1;

            float fx = srcX - (int)srcX;
            float fy = srcY - (int)srcY;
            if (fx < 0) fx = 0; else if (fx > 1) fx = 1;
            if (fy < 0) fy = 0; else if (fy > 1) fy = 1;

            const unsigned char* p00 = rgbaPixels + (y0 * width + x0) * 4;
            const unsigned char* p10 = rgbaPixels + (y0 * width + x1) * 4;
            const unsigned char* p01 = rgbaPixels + (y1 * width + x0) * 4;
            const unsigned char* p11 = rgbaPixels + (y1 * width + x1) * 4;

            for (int c = 0; c < 3; c++) {
                float v = (1.0f - fx) * (1.0f - fy) * (float)p00[c] +
                          fx * (1.0f - fy) * (float)p10[c] +
                          (1.0f - fx) * fy * (float)p01[c] +
                          fx * fy * (float)p11[c];
                g_inputTensor[c * imgH * imgW + y * imgW + x] = v * stdv;
            }
        }
    }

    int64_t inputShape[] = { 1, 3, (int64_t)imgH, (int64_t)imgW };
    size_t inputSize = imgW * imgH * 3 * sizeof(float);

    OrtValue* inputTensor = nullptr;
    OrtStatus* st = api->CreateTensorWithDataAsOrtValue(
        g_memInfo,
        g_inputTensor.data(),
        inputSize,
        inputShape, 4,
        ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,
        &inputTensor);
    if (st) { ORT_CHECK(st, "CreateTensor"); return results; }

    OrtValue* outputTensor = nullptr;
    const char* inputNames[]  = { g_inputName };
    const char* outputNames[] = { g_outputName };

    st = api->Run(g_session, nullptr,
                  inputNames, (const OrtValue* const*)&inputTensor, 1,
                  outputNames, 1,
                  &outputTensor);
    api->ReleaseValue(inputTensor);
    if (st) { ORT_CHECK(st, "Run"); return results; }

    float* outputData = nullptr;
    st = api->GetTensorMutableData(outputTensor, (void**)&outputData);
    if (st) { ORT_CHECK(st, "GetTensorMutableData"); api->ReleaseValue(outputTensor); return results; }

    int numPreds = g_numAnchors;

    struct Box { float cx, cy, w, h; int cls; float conf; };
    std::vector<Box> boxes;
    boxes.reserve(numPreds / 4);

    for (int i = 0; i < numPreds; i++) {
        float cx = outputData[i];
        float cy = outputData[numPreds + i];
        float bw = outputData[2 * numPreds + i];
        float bh = outputData[3 * numPreds + i];

        float maxConf = 0.0f;
        int bestCls = -1;
        for (int c = 0; c < g_numClasses; c++) {
            float conf = outputData[(4 + c) * numPreds + i];
            if (conf > maxConf) {
                maxConf = conf;
                bestCls = c;
            }
        }

        if (maxConf >= confThreshold) {
            float bx = (cx - bw * 0.5f - padX) / scaleX;
            float by = (cy - bh * 0.5f - padY) / scaleY;
            float bw2 = bw / scaleX;
            float bh2 = bh / scaleY;

            bx = (bx < 0) ? 0 : (bx > (float)width  ? (float)width  : bx);
            by = (by < 0) ? 0 : (by > (float)height ? (float)height : by);
            if (bx + bw2 > (float)width)  bw2 = (float)width  - bx;
            if (by + bh2 > (float)height) bh2 = (float)height - by;

            boxes.push_back({ bx, by, bw2, bh2, bestCls, maxConf });
        }
    }

    api->ReleaseValue(outputTensor);

    std::sort(boxes.begin(), boxes.end(),
              [](const Box& a, const Box& b) { return a.conf > b.conf; });

    std::vector<bool> suppressed(boxes.size(), false);
    for (size_t i = 0; i < boxes.size(); i++) {
        if (suppressed[i]) continue;
        for (size_t j = i + 1; j < boxes.size(); j++) {
            if (suppressed[j]) continue;
            if (boxes[i].cls != boxes[j].cls) continue;

            float x1 = std::max(boxes[i].cx, boxes[j].cx);
            float y1 = std::max(boxes[i].cy, boxes[j].cy);
            float x2 = std::min(boxes[i].cx + boxes[i].w, boxes[j].cx + boxes[j].w);
            float y2 = std::min(boxes[i].cy + boxes[i].h, boxes[j].cy + boxes[j].h);

            float inter = 0.0f;
            if (x2 > x1 && y2 > y1) inter = (x2 - x1) * (y2 - y1);

            float area1 = boxes[i].w * boxes[i].h;
            float area2 = boxes[j].w * boxes[j].h;
            float iou = inter / (area1 + area2 - inter + 1e-6f);

            if (iou > nmsThreshold) {
                suppressed[j] = true;
            }
        }
    }

    for (size_t i = 0; i < boxes.size(); i++) {
        if (suppressed[i]) continue;
        YoloBox yb;
        yb.classId = boxes[i].cls;
        yb.className = (boxes[i].cls >= 0 && boxes[i].cls < (int)g_classNames.size())
                       ? g_classNames[boxes[i].cls] : "unknown";
        yb.confidence = boxes[i].conf;
        yb.x = (int)boxes[i].cx;
        yb.y = (int)boxes[i].cy;
        yb.w = (int)boxes[i].w;
        yb.h = (int)boxes[i].h;
        yb.centerX = yb.x + yb.w / 2;
        yb.centerY = yb.y + yb.h / 2;
        results.push_back(yb);
    }

    return results;
}

std::string GetModelsDir() {
    wchar_t wbuf[MAX_PATH];
    GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
    std::wstring wdir(wbuf);
    size_t pos = wdir.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return ".\\scripts\\models\\";
    wdir = wdir.substr(0, pos) + L"\\scripts\\models\\";

    int len = WideCharToMultiByte(CP_UTF8, 0, wdir.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return ".\\scripts\\models\\";
    std::string dir(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wdir.c_str(), -1, &dir[0], len, nullptr, nullptr);
    return dir;
}

static void ScanModelsRecursive(const std::wstring& searchDir, const std::wstring& baseDir,
                                 std::vector<YoloModelInfo>& models) {
    WIN32_FIND_DATAW fd;
    HANDLE hFind;
    const wchar_t* exts[] = { L"*.aism", L"*.onnx" };
    for (int e = 0; e < 2; e++) {
    std::wstring searchPath = searchDir + exts[e];
    hFind = FindFirstFileW(searchPath.c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            int len = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, nullptr, 0, nullptr, nullptr);
            if (len > 0) {
                std::string name(len - 1, '\0');
                WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, &name[0], len, nullptr, nullptr);

                // Build relative path: subfolder/file.onnx or file.onnx
                std::wstring fullPath = searchDir + fd.cFileName;
                std::wstring relPath = fullPath.substr(baseDir.length());
                int rlen = WideCharToMultiByte(CP_UTF8, 0, relPath.c_str(), -1, nullptr, 0, nullptr, nullptr);
                std::string relName;
                if (rlen > 0) {
                    relName.resize(rlen - 1);
                    WideCharToMultiByte(CP_UTF8, 0, relPath.c_str(), -1, &relName[0], rlen, nullptr, nullptr);
                }

                int flen = WideCharToMultiByte(CP_UTF8, 0, fullPath.c_str(), -1, nullptr, 0, nullptr, nullptr);
                if (flen > 0) {
                    std::string fullName(flen - 1, '\0');
                    WideCharToMultiByte(CP_UTF8, 0, fullPath.c_str(), -1, &fullName[0], flen, nullptr, nullptr);
                    YoloModelInfo info;
                    info.path = fullName;
                    info.name = relName;
                    models.push_back(info);
                }
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    }

    // Recurse into subdirectories
    std::wstring subSearch = searchDir + L"*";
    hFind = FindFirstFileW(subSearch.c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0) {
                    ScanModelsRecursive(searchDir + fd.cFileName + L"\\", baseDir, models);
                }
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
}

std::vector<YoloModelInfo> YoloScanModelsFromDir(const std::string& dir) {
    std::vector<YoloModelInfo> models;
    if (dir.empty()) return models;
    // 转宽字符创建目录
    int wlen = MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return models;
    std::wstring wdir(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, &wdir[0], wlen);
    CreateDirectoryW(wdir.c_str(), nullptr);

    ScanModelsRecursive(wdir, wdir, models);
    return models;
}
