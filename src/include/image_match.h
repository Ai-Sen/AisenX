#pragma once
#include <string>
#include <vector>

struct ImageData {
    int width = 0;
    int height = 0;
    std::vector<unsigned char> pixels;

    unsigned char* operator()(int x, int y) {
        return &pixels[(y * width + x) * 4];
    }
    const unsigned char* operator()(int x, int y) const {
        return &pixels[(y * width + x) * 4];
    }
};

struct MatchResult {
    bool found = false;
    float score = 0.0f;   // 匹配关键点数（越多越好）
    int x = 0;            // 匹配区域中心 X
    int y = 0;            // 匹配区域中心 Y
    int w = 0;            // 匹配区域宽度
    int h = 0;            // 匹配区域高度
};

ImageData CaptureScreen(int x, int y, int w, int h);
ImageData LoadPNG(const std::string& path);

// ORB 特征匹配（尺度不变）
// threshold: 最少匹配关键点数
// searchX/Y/W/H: 搜索区域（0=全屏）
MatchResult MatchTemplate(const ImageData& screen, const ImageData& tmpl, float threshold,
                          int searchX, int searchY, int searchW, int searchH);

// ORB 特征点匹配（尺度不变，一张模板适配所有分辨率）
// threshold: 最少匹配点数（默认10）
// searchX/Y/W/H: 搜索区域（0=全屏）
MatchResult MatchORB(const ImageData& screen, const ImageData& tmpl, int minMatchCount,
                     int searchX, int searchY, int searchW, int searchH);

std::string GetTemplatesPath();
std::vector<std::string> ListTemplateFiles();
