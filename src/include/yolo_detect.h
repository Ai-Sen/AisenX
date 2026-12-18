#pragma once
#include <string>
#include <vector>

struct YoloBox {
    int classId = -1;
    std::string className;
    float confidence = 0.0f;
    int x = 0, y = 0, w = 0, h = 0;
    int centerX = 0, centerY = 0;
};

bool YoloLoadModel(const std::string& modelPath, const std::string& classesPath, bool useGpu = false);
void YoloUnloadModel();
bool YoloIsLoaded();
std::string YoloGetLoadedModelPath();

std::vector<YoloBox> YoloDetect(
    const unsigned char* rgbaPixels,
    int width, int height,
    float confThreshold,
    float nmsThreshold);

struct YoloModelInfo {
    std::string path;
    std::string name;
};
std::vector<YoloModelInfo> YoloScanModelsFromDir(const std::string& dir);
std::string GetModelsDir();
