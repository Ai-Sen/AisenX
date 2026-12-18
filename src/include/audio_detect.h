#pragma once
#include <string>
#include <vector>

// 音频频谱模板（多帧）
struct AudioSpectrum {
    std::string filePath;
    std::vector<std::vector<float>> frames;  // 多帧 FFT 幅度谱
    int sampleRate = 16000;
    int fftSize = 2048;
    int hopSize = 1024;   // 帧移（50%重叠）
};

// 加载音频文件并生成频谱模板（支持 WAV/MP3/OGG）
bool LoadAudioSpectrum(const std::string& filePath, AudioSpectrum& out);

// 监听系统音频并在指定时间内检测是否匹配模板
// 返回 true = 检测到, false = 未检测到
// threshold: 匹配阈值 0~1
// listenMs: 监听时长(ms)
bool DetectSystemAudio(const AudioSpectrum& tmpl, float threshold, int listenMs);

// 列出 scripts/audios/ 目录下的音频文件
std::vector<std::string> ListAudioFiles();
