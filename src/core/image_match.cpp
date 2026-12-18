#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wingdi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <shlwapi.h>
#include <ctime>
#include <QtZlib/zlib.h>

#include "image_match.h"

// OpenCV
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/features2d.hpp>
#include <opencv2/calib3d.hpp>

static void WriteLog(const std::string& msg) {
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring logPath = exePath;
    size_t pos = logPath.find_last_of(L"\\/");
    if (pos != std::wstring::npos) logPath = logPath.substr(0, pos + 1);
    logPath += L"debug.log";

    // 检查文件是否存在，不存在则创建并写入 UTF-8 BOM
    DWORD fileAttr = GetFileAttributesW(logPath.c_str());
    bool isNewFile = (fileAttr == INVALID_FILE_ATTRIBUTES);

    SYSTEMTIME st;
    GetLocalTime(&st);
    char timeStr[32];
    snprintf(timeStr, sizeof(timeStr), "[%04d-%02d-%02d %02d:%02d:%02d.%03d]",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    FILE* fp = _wfopen(logPath.c_str(), L"ab");
    if (fp) {
        if (isNewFile) {
            unsigned char bom[] = {0xEF, 0xBB, 0xBF};
            fwrite(bom, 1, 3, fp);
        }
        fprintf(fp, "%s %s\r\n", timeStr, msg.c_str());
        fclose(fp);
    }
}

std::string GetTemplatesPath() {
    wchar_t wbuf[MAX_PATH];
    GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
    int len = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return ".\\templates\\";
    std::string exePath(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, &exePath[0], len, nullptr, nullptr);
    size_t pos = exePath.find_last_of("\\/");
    return exePath.substr(0, pos) + "\\scripts\\templates\\";
}

ImageData CaptureScreen(int x, int y, int w, int h) {
    ImageData img;
    if (w <= 0 || h <= 0) return img;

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

    img.width = w;
    img.height = h;
    img.pixels.resize(w * h * 4);
    GetDIBits(hMem, hBmp, 0, h, img.pixels.data(), (BITMAPINFO*)&bi, DIB_RGB_COLORS);

    for (int i = 0; i < w * h; i++) {
        unsigned char* p = &img.pixels[i * 4];
        unsigned char b = p[0], g = p[1], r = p[2];
        p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
    }

    SelectObject(hMem, hOld);
    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);
    return img;
}

static unsigned char ReadByte(const unsigned char*& p, const unsigned char* end) {
    return (p < end) ? *p++ : 0;
}

static unsigned int ReadU32BE(const unsigned char*& p, const unsigned char* end) {
    unsigned int v = 0;
    v |= (unsigned int)ReadByte(p, end) << 24;
    v |= (unsigned int)ReadByte(p, end) << 16;
    v |= (unsigned int)ReadByte(p, end) << 8;
    v |= (unsigned int)ReadByte(p, end);
    return v;
}

static const unsigned char* FindChunk(const unsigned char* data, size_t size, const char* type, size_t& chunkLen) {
    const unsigned char* p = data + 8;
    const unsigned char* end = data + size;
    while (p + 12 <= end) {
        const unsigned char* q = p;
        unsigned int len = ReadU32BE(q, end);
        if (q + 4 + len + 4 > end) break;
        if (memcmp(q, type, 4) == 0) {
            chunkLen = len;
            return q + 4;
        }
        p = q + 4 + len + 4;
    }
    return nullptr;
}

// GDI+ 全局初始化（只初始化一次）
static ULONG_PTR s_gdiplusToken = 0;
static bool s_gdiplusInited = false;

static void EnsureGdiplus() {
    if (!s_gdiplusInited) {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::Status st = Gdiplus::GdiplusStartup(&s_gdiplusToken, &input, nullptr);
        if (st != Gdiplus::Ok) {
            WriteLog("GDI+ 初始化失败: " + std::to_string((int)st));
        }
        s_gdiplusInited = true;
    }
}

ImageData LoadPNG(const std::string& path) {
    ImageData img;

    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return img;
    std::wstring wpath(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);

    // 检查文件是否存在和大小
    HANDLE hFile = CreateFileW(wpath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        WriteLog("LoadPNG: 无法打开文件 " + path + " error=" + std::to_string(GetLastError()));
        return img;
    }
    LARGE_INTEGER fileSize;
    GetFileSizeEx(hFile, &fileSize);
    CloseHandle(hFile);

    if (fileSize.QuadPart <= 0) {
        WriteLog("LoadPNG: 文件为空 " + path);
        return img;
    }

    WriteLog("LoadPNG: 文件大小=" + std::to_string(fileSize.QuadPart) + " bytes path=" + path);

    EnsureGdiplus();

    Gdiplus::Bitmap bmp(wpath.c_str());

    img.width = (int)bmp.GetWidth();
    img.height = (int)bmp.GetHeight();

    Gdiplus::Status st = bmp.GetLastStatus();
    if (st != Gdiplus::Ok || img.width <= 0 || img.height <= 0) {
        WriteLog("LoadPNG: GDI+路径加载失败 status=" + std::to_string((int)st)
                 + " 尝试内存流加载...");

        // 备用方案：读取文件到内存，用GDI+内存流加载
        std::vector<unsigned char> fileData(fileSize.QuadPart);
        hFile = CreateFileW(wpath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (hFile != INVALID_HANDLE_VALUE) {
            DWORD bytesRead = 0;
            ReadFile(hFile, fileData.data(), (DWORD)fileData.size(), &bytesRead, nullptr);
            CloseHandle(hFile);

            // 创建内存流
            HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, fileData.size());
            if (hMem) {
                void* pMem = GlobalLock(hMem);
                memcpy(pMem, fileData.data(), fileData.size());
                GlobalUnlock(hMem);

                IStream* pStream = nullptr;
                if (CreateStreamOnHGlobal(hMem, TRUE, &pStream) == S_OK) {
                    Gdiplus::Bitmap bmpStream(pStream);
                    pStream->Release();

                    img.width = (int)bmpStream.GetWidth();
                    img.height = (int)bmpStream.GetHeight();

                    if (bmpStream.GetLastStatus() == Gdiplus::Ok && img.width > 0 && img.height > 0) {
                        img.pixels.resize(img.width * img.height * 4);
                        Gdiplus::BitmapData bmpData;
                        Gdiplus::Rect rect(0, 0, img.width, img.height);
                        if (bmpStream.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &bmpData) == Gdiplus::Ok) {
                            for (int y = 0; y < img.height; y++) {
                                const unsigned char* src = (const unsigned char*)bmpData.Scan0 + y * bmpData.Stride;
                                unsigned char* dst = &img.pixels[y * img.width * 4];
                                for (int x = 0; x < img.width; x++) {
                                    dst[x * 4 + 0] = src[x * 4 + 2];
                                    dst[x * 4 + 1] = src[x * 4 + 1];
                                    dst[x * 4 + 2] = src[x * 4 + 0];
                                    dst[x * 4 + 3] = src[x * 4 + 3];
                                }
                            }
                            bmpStream.UnlockBits(&bmpData);
                            WriteLog("LoadPNG: 内存流加载成功 " + std::to_string(img.width) + "x" + std::to_string(img.height));
                            return img;
                        }
                    }
                }
            }
        }

        WriteLog("LoadPNG: 所有加载方式均失败");
        return img;
    }

    img.pixels.resize(img.width * img.height * 4);

    Gdiplus::BitmapData bmpData;
    Gdiplus::Rect rect(0, 0, img.width, img.height);
    if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &bmpData) != Gdiplus::Ok) {
        WriteLog("LoadPNG: LockBits失败");
        return img;
    }

    for (int y = 0; y < img.height; y++) {
        const unsigned char* src = (const unsigned char*)bmpData.Scan0 + y * bmpData.Stride;
        unsigned char* dst = &img.pixels[y * img.width * 4];
        for (int x = 0; x < img.width; x++) {
            dst[x * 4 + 0] = src[x * 4 + 2]; // R
            dst[x * 4 + 1] = src[x * 4 + 1]; // G
            dst[x * 4 + 2] = src[x * 4 + 0]; // B
            dst[x * 4 + 3] = src[x * 4 + 3]; // A
        }
    }

    bmp.UnlockBits(&bmpData);
    WriteLog("LoadPNG: GDI+加载成功 " + std::to_string(img.width) + "x" + std::to_string(img.height));
    return img;
}

// ============================================================


// ============================================================
// NCC 多尺度模板匹配（归一化互相关 + 图像金字塔）
// ============================================================
MatchResult MatchTemplate(const ImageData& screen, const ImageData& tmpl, float threshold,
                          int searchX, int searchY, int searchW, int searchH) {
    MatchResult result;
    if (tmpl.width <= 0 || tmpl.height <= 0 || screen.width <= 0 || screen.height <= 0) return result;

    int sx = (searchW > 0) ? searchX : 0;
    int sy = (searchH > 0) ? searchY : 0;
    int sw = (searchW > 0) ? searchW : screen.width;
    int sh = (searchH > 0) ? searchH : screen.height;

    // 裁剪搜索区域为 cv::Mat
    cv::Mat sceneRGBA(sh, sw, CV_8UC4);
    for (int y = 0; y < sh; y++) {
        for (int x = 0; x < sw; x++) {
            int srcX = sx + x, srcY = sy + y;
            if (srcX >= 0 && srcX < screen.width && srcY >= 0 && srcY < screen.height)
                memcpy(sceneRGBA.ptr(y, x), &screen.pixels[(srcY * screen.width + srcX) * 4], 4);
            else
                memset(sceneRGBA.ptr(y, x), 0, 4);
        }
    }
    cv::Mat sceneGray;
    cv::cvtColor(sceneRGBA, sceneGray, cv::COLOR_RGBA2GRAY);

    cv::Mat templRGBA(tmpl.height, tmpl.width, CV_8UC4, (void*)tmpl.pixels.data());
    cv::Mat templGray;
    cv::cvtColor(templRGBA, templGray, cv::COLOR_RGBA2GRAY);

    if (sceneGray.empty() || templGray.empty()) return result;

    // 多尺度匹配（覆盖 0.15x ~ 5.0x，兼容 480p~4K+）
    float scales[] = {1.0f, 0.75f, 1.25f, 0.5f, 1.5f, 0.6f, 1.4f, 0.85f, 0.4f, 2.0f, 0.3f, 2.5f, 0.25f, 3.0f, 0.2f, 4.0f, 0.15f, 5.0f};
    int numScales = sizeof(scales) / sizeof(scales[0]);
    float bestScore = 0;
    int bestX = 0, bestY = 0, bestW = 0, bestH = 0;
    float bestScale = 1.0f;
    float matchThreshold = (threshold > 0 && threshold < 1.0f) ? threshold : 0.80f;

    for (int si = 0; si < numScales; si++) {
        float scale = scales[si];
        int tw = (int)(tmpl.width * scale);
        int th = (int)(tmpl.height * scale);
        if (tw < 4 || th < 4 || tw > sw || th > sh) continue;

        cv::Mat scaledTmpl;
        cv::resize(templGray, scaledTmpl, cv::Size(tw, th));

        cv::Mat resultMap;
        cv::matchTemplate(sceneGray, scaledTmpl, resultMap, cv::TM_CCOEFF_NORMED);

        double minVal, maxVal;
        cv::Point minLoc, maxLoc;
        cv::minMaxLoc(resultMap, &minVal, &maxVal, &minLoc, &maxLoc);

        if ((float)maxVal > bestScore) {
            bestScore = (float)maxVal;
            bestX = maxLoc.x;
            bestY = maxLoc.y;
            bestW = tw;
            bestH = th;
            bestScale = scale;
        }

        // 调试：记录每个尺度的分数
        WriteLog("[NCC] scale=" + std::to_string(scale) + " size=" + std::to_string(tw) + "x" + std::to_string(th) + " score=" + std::to_string(maxVal));

        // 早退：找到很好的匹配
        if (bestScore >= matchThreshold + 0.1f) break;
    }

    WriteLog("[NCC匹配] 最佳分数=" + std::to_string(bestScore)
             + " 缩放=" + std::to_string(bestScale)
             + " 阈值=" + std::to_string(matchThreshold)
             + " 位置=(" + std::to_string(bestX + sx) + "," + std::to_string(bestY + sy) + ")"
             + " 尺寸=" + std::to_string(bestW) + "x" + std::to_string(bestH));

    if (bestScore >= matchThreshold) {
        result.found = true;
        result.score = bestScore;
        result.x = bestX + bestW / 2;   // 匹配区域中心（相对于输入）
        result.y = bestY + bestH / 2;
        result.w = bestW;
        result.h = bestH;
    }

    return result;
}



// ============================================================
// ORB 特征点匹配（尺度不变，一张模板适配所有分辨率）
// ============================================================
MatchResult MatchORB(const ImageData& screen, const ImageData& tmpl, int minMatchCount,
                     int searchX, int searchY, int searchW, int searchH) {
    MatchResult result;
    if (tmpl.width <= 0 || tmpl.height <= 0 || screen.width <= 0 || screen.height <= 0) return result;
    if (minMatchCount <= 0) minMatchCount = 10;

    int sx = (searchW > 0) ? searchX : 0;
    int sy = (searchH > 0) ? searchY : 0;
    int sw = (searchW > 0) ? searchW : screen.width;
    int sh = (searchH > 0) ? searchH : screen.height;

    // 截屏区域 → 灰度
    cv::Mat sceneRGBA(sh, sw, CV_8UC4);
    for (int y = 0; y < sh; y++) {
        for (int x = 0; x < sw; x++) {
            int srcX = sx + x, srcY = sy + y;
            if (srcX >= 0 && srcX < screen.width && srcY >= 0 && srcY < screen.height)
                memcpy(sceneRGBA.ptr(y, x), &screen.pixels[(srcY * screen.width + srcX) * 4], 4);
            else
                memset(sceneRGBA.ptr(y, x), 0, 4);
        }
    }
    cv::Mat sceneGray;
    cv::cvtColor(sceneRGBA, sceneGray, cv::COLOR_RGBA2GRAY);

    // 模板 → 灰度（小模板自动放大以提取更多特征点）
    cv::Mat templRGBA(tmpl.height, tmpl.width, CV_8UC4, (void*)tmpl.pixels.data());
    cv::Mat templGray;
    cv::cvtColor(templRGBA, templGray, cv::COLOR_RGBA2GRAY);

    // 模板太小（短边<80px）时放大到至少 80px，提高特征点提取率
    if (templGray.rows < 80 || templGray.cols < 80) {
        float scaleUp = 80.0f / std::min(templGray.rows, templGray.cols);
        if (scaleUp > 1.0f) {
            cv::Mat enlarged;
            cv::resize(templGray, enlarged, cv::Size(), scaleUp, scaleUp, cv::INTER_CUBIC);
            templGray = enlarged;
            WriteLog("[ORB] 模板放大 " + std::to_string(tmpl.width) + "x" + std::to_string(tmpl.height)
                     + " → " + std::to_string(templGray.cols) + "x" + std::to_string(templGray.rows));
        }
    }

    if (sceneGray.empty() || templGray.empty()) return result;

    // ORB 检测 + 描述子计算
    cv::Ptr<cv::ORB> orb = cv::ORB::create(1000);
    std::vector<cv::KeyPoint> kpScene, kpTempl;
    cv::Mat descScene, descTempl;

    orb->detectAndCompute(sceneGray, cv::noArray(), kpScene, descScene);
    orb->detectAndCompute(templGray, cv::noArray(), kpTempl, descTempl);

    if (descScene.empty() || descTempl.empty() || kpScene.empty() || kpTempl.empty()) {
        WriteLog("[ORB] 特征点不足: scene=" + std::to_string(kpScene.size()) + " templ=" + std::to_string(kpTempl.size()));
        return result;
    }

    // BFMatcher + Hamming距离匹配
    cv::BFMatcher matcher(cv::NORM_HAMMING);
    std::vector<std::vector<cv::DMatch>> knnMatches;
    matcher.knnMatch(descTempl, descScene, knnMatches, 2);

    // Lowe's ratio test 过滤优质匹配，单个匹配直接通过
    std::vector<cv::DMatch> goodMatches;
    for (auto& m : knnMatches) {
        if (m.size() == 1) {
            goodMatches.push_back(m[0]);
        } else if (m.size() == 2 && m[0].distance < 0.75f * m[1].distance) {
            goodMatches.push_back(m[0]);
        }
    }

    WriteLog("[ORB] 关键点: scene=" + std::to_string(kpScene.size()) + " templ=" + std::to_string(kpTempl.size())
             + " 总匹配=" + std::to_string(knnMatches.size()) + " 优质匹配=" + std::to_string(goodMatches.size())
             + " 阈值=" + std::to_string(minMatchCount));

    if ((int)goodMatches.size() < minMatchCount) {
        result.score = (float)goodMatches.size();
        return result;
    }

    // 计算匹配点的包围框，确定目标位置
    float minX = 1e9f, minY = 1e9f, maxX = 0, maxY = 0;
    for (auto& m : goodMatches) {
        float px = kpScene[m.trainIdx].pt.x;
        float py = kpScene[m.trainIdx].pt.y;
        if (px < minX) minX = px;
        if (py < minY) minY = py;
        if (px > maxX) maxX = px;
        if (py > maxY) maxY = py;
    }

    result.found = true;
    result.score = (float)goodMatches.size();
    result.x = (int)((minX + maxX) / 2);  // 中心X（相对于搜索区域）
    result.y = (int)((minY + maxY) / 2);  // 中心Y
    result.w = (int)(maxX - minX);
    result.h = (int)(maxY - minY);
    if (result.w < 1) result.w = tmpl.width;
    if (result.h < 1) result.h = tmpl.height;

    return result;
}



std::vector<std::string> ListTemplateFiles() {
    std::vector<std::string> files;
    std::string dir = GetTemplatesPath();

    int wlen = MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return files;
    std::wstring wdir(wlen - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, &wdir[0], wlen);
    CreateDirectoryW(wdir.c_str(), nullptr);

    std::wstring searchPath = wdir + L"*.png";
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(searchPath.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return files;

    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        int len = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, nullptr, 0, nullptr, nullptr);
        if (len > 0) {
            std::string name(len - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, &name[0], len, nullptr, nullptr);
            files.push_back(name);
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
    return files;
}
