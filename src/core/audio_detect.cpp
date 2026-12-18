#include "audio_detect.h"
#include "globals.h"
#include <windows.h>
#include <mmreg.h>
#include <Audioclient.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <thread>
#include <atomic>

// ============================================================
// 简单 FFT (Cooley-Tukey radix-2, in-place)
// ============================================================
static void FFT(std::vector<float>& real, std::vector<float>& imag) {
    int n = (int)real.size();
    if (n <= 1) return;
    // bit-reversal permutation
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(real[i], real[j]);
            std::swap(imag[i], imag[j]);
        }
    }
    // butterfly
    for (int len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * 3.14159265f / len;
        float wR = cosf(ang), wI = sinf(ang);
        for (int i = 0; i < n; i += len) {
            float curR = 1.0f, curI = 0.0f;
            for (int j = 0; j < len / 2; j++) {
                float uR = real[i + j], uI = imag[i + j];
                float vR = real[i + j + len/2] * curR - imag[i + j + len/2] * curI;
                float vI = real[i + j + len/2] * curI + imag[i + j + len/2] * curR;
                real[i + j] = uR + vR;
                imag[i + j] = uI + vI;
                real[i + j + len/2] = uR - vR;
                imag[i + j + len/2] = uI - vI;
                float newR = curR * wR - curI * wI;
                curI = curR * wI + curI * wR;
                curR = newR;
            }
        }
    }
}

// 从 PCM 数据计算幅度谱
static std::vector<float> ComputeMagnitudeSpectrum(const float* samples, int numSamples, int fftSize) {
    std::vector<float> real(fftSize, 0.0f), imag(fftSize, 0.0f);
    // 汉宁窗 + 复制到实部
    for (int i = 0; i < fftSize && i < numSamples; i++) {
        float w = 0.5f * (1.0f - cosf(2.0f * 3.14159265f * i / (fftSize - 1)));
        real[i] = samples[i] * w;
    }
    FFT(real, imag);
    int half = fftSize / 2;
    std::vector<float> mag(half);
    for (int i = 0; i < half; i++) {
        mag[i] = sqrtf(real[i] * real[i] + imag[i] * imag[i]);
    }
    return mag;
}

// 余弦相似度
static float CosineSimilarity(const std::vector<float>& a, const std::vector<float>& b) {
    int n = std::min((int)a.size(), (int)b.size());
    if (n == 0) return 0.0f;
    float dot = 0, na = 0, nb = 0;
    for (int i = 0; i < n; i++) {
        dot += a[i] * b[i];
        na  += a[i] * a[i];
        nb  += b[i] * b[i];
    }
    float denom = sqrtf(na) * sqrtf(nb);
    return (denom > 1e-10f) ? (dot / denom) : 0.0f;
}

// ============================================================
// WAV 文件解析
// ============================================================
struct WavData {
    std::vector<float> samples;  // 单声道 float [-1,1]
    int sampleRate = 0;
    int channels = 0;
};

static bool ParseWav(const std::string& path, WavData& out) {
    // UTF-8 → 宽字符路径，支持中文文件名
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wpath(wlen > 0 ? wlen - 1 : 0, L'\0');
    if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);
    FILE* f = _wfopen(wpath.c_str(), L"rb");
    if (!f) { WriteLog("[音频识别] 无法打开文件: " + path); return false; }

    char riff[4]; fread(riff, 1, 4, f);
    if (memcmp(riff, "RIFF", 4) != 0) { fclose(f); return false; }
    fseek(f, 4, SEEK_CUR); // file size
    char wave[4]; fread(wave, 1, 4, f);
    if (memcmp(wave, "WAVE", 4) != 0) { fclose(f); return false; }

    uint16_t audioFmt = 0, bitsPerSample = 0, channels = 0;
    uint32_t sampleRate = 0, dataSize = 0;
    bool foundFmt = false, foundData = false;
    std::vector<uint8_t> rawData;

    while (!foundData) {
        char chunkId[4]; uint32_t chunkSize;
        if (fread(chunkId, 1, 4, f) != 4) break;
        if (fread(&chunkSize, 4, 1, f) != 1) break;

        if (memcmp(chunkId, "fmt ", 4) == 0) {
            fread(&audioFmt, 2, 1, f);
            fread(&channels, 2, 1, f);
            fread(&sampleRate, 4, 1, f);
            fseek(f, 4, SEEK_CUR); // byte rate
            fseek(f, 2, SEEK_CUR); // block align
            fread(&bitsPerSample, 2, 1, f);
            if (chunkSize > 16) fseek(f, chunkSize - 16, SEEK_CUR);
            foundFmt = true;
        } else if (memcmp(chunkId, "data", 4) == 0) {
            rawData.resize(chunkSize);
            fread(rawData.data(), 1, chunkSize, f);
            dataSize = chunkSize;
            foundData = true;
        } else {
            fseek(f, chunkSize, SEEK_CUR);
        }
    }
    fclose(f);
    if (!foundFmt || !foundData) return false;

    out.sampleRate = (int)sampleRate;
    out.channels = (int)channels;
    int bytesPerSample = bitsPerSample / 8;
    int totalSamples = dataSize / bytesPerSample / channels;
    out.samples.resize(totalSamples);

    if (audioFmt == 1) { // PCM
        for (int i = 0; i < totalSamples; i++) {
            float sum = 0;
            for (int c = 0; c < channels; c++) {
                int idx = (i * channels + c) * bytesPerSample;
                if (bitsPerSample == 16) {
                    int16_t s; memcpy(&s, &rawData[idx], 2);
                    sum += s / 32768.0f;
                } else if (bitsPerSample == 8) {
                    sum += (rawData[idx] - 128) / 128.0f;
                }
            }
            out.samples[i] = sum / channels;
        }
    } else if (audioFmt == 3) { // IEEE float
        for (int i = 0; i < totalSamples; i++) {
            float sum = 0;
            for (int c = 0; c < channels; c++) {
                float s; memcpy(&s, &rawData[(i * channels + c) * 4], 4);
                sum += s;
            }
            out.samples[i] = sum / channels;
        }
    } else {
        return false; // 不支持的格式
    }
    return true;
}

// 重采样（简单线性插值）
static std::vector<float> Resample(const std::vector<float>& src, int srcRate, int dstRate, int maxSamples) {
    if (srcRate == dstRate) {
        int n = std::min((int)src.size(), maxSamples);
        return std::vector<float>(src.begin(), src.begin() + n);
    }
    int outLen = (int)((int64_t)src.size() * dstRate / srcRate);
    outLen = std::min(outLen, maxSamples);
    std::vector<float> dst(outLen);
    double ratio = (double)srcRate / dstRate;
    for (int i = 0; i < outLen; i++) {
        double pos = i * ratio;
        int idx = (int)pos;
        float frac = (float)(pos - idx);
        float a = (idx < (int)src.size()) ? src[idx] : 0.0f;
        float b = (idx + 1 < (int)src.size()) ? src[idx + 1] : 0.0f;
        dst[i] = a + frac * (b - a);
    }
    return dst;
}

// ============================================================
// MP3 解码（minimp3）
// ============================================================
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

static bool ParseMp3(const std::string& path, WavData& out) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wpath(wlen > 0 ? wlen - 1 : 0, L'\0');
    if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);
    FILE* f = _wfopen(wpath.c_str(), L"rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long fileSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> mp3Data(fileSize);
    fread(mp3Data.data(), 1, fileSize, f);
    fclose(f);

    static mp3dec_t mp3d;
    mp3dec_init(&mp3d);
    mp3dec_frame_info_t info;
    std::vector<float> allSamples;
    int samplesLeft = (int)mp3Data.size();
    uint8_t* ptr = mp3Data.data();
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];

    while (samplesLeft > 0) {
        int samples = mp3dec_decode_frame(&mp3d, ptr, samplesLeft, pcm, &info);
        if (samples == 0 && info.frame_bytes == 0) break;
        if (info.frame_bytes > 0) {
            ptr += info.frame_bytes;
            samplesLeft -= info.frame_bytes;
        }
        if (samples > 0) {
            for (int i = 0; i < samples * info.channels; i++) {
                allSamples.push_back(pcm[i] / 32768.0f);
            }
            out.sampleRate = info.hz;
            out.channels = info.channels;
        }
    }

    // 转为单声道
    if (out.channels > 1) {
        int monoLen = (int)allSamples.size() / out.channels;
        std::vector<float> mono(monoLen);
        for (int i = 0; i < monoLen; i++) {
            float sum = 0;
            for (int c = 0; c < out.channels; c++) sum += allSamples[i * out.channels + c];
            mono[i] = sum / out.channels;
        }
        out.samples = std::move(mono);
        out.channels = 1;
    } else {
        out.samples = std::move(allSamples);
    }
    return !out.samples.empty();
}

// ============================================================
// OGG 解码（stb_vorbis）
// ============================================================
#define STB_VORBIS_IMPLEMENTATION
#include "stb_vorbis.c"

static bool ParseOgg(const std::string& path, WavData& out) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wpath(wlen > 0 ? wlen - 1 : 0, L'\0');
    if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);
    FILE* f = _wfopen(wpath.c_str(), L"rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long fileSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> oggData(fileSize);
    fread(oggData.data(), 1, fileSize, f);
    fclose(f);

    int error = 0;
    stb_vorbis* vorbis = stb_vorbis_open_memory(oggData.data(), fileSize, &error, nullptr);
    if (!vorbis) return false;

    stb_vorbis_info info = stb_vorbis_get_info(vorbis);
    out.sampleRate = info.sample_rate;
    out.channels = info.channels;

    const int bufSize = 4096;
    float** outputs;
    int totalSamples = 0;
    std::vector<float> allSamples;

    while (true) {
        int n = stb_vorbis_get_samples_float_interleaved(vorbis, info.channels, nullptr, 0);
        if (n == 0) break;
        std::vector<float> buf(n * info.channels);
        int got = stb_vorbis_get_samples_float_interleaved(vorbis, info.channels, buf.data(), n * info.channels);
        if (got == 0) break;
        allSamples.insert(allSamples.end(), buf.begin(), buf.begin() + got * info.channels);
    }
    stb_vorbis_close(vorbis);

    // 转为单声道
    if (info.channels > 1) {
        int monoLen = (int)allSamples.size() / info.channels;
        std::vector<float> mono(monoLen);
        for (int i = 0; i < monoLen; i++) {
            float sum = 0;
            for (int c = 0; c < info.channels; c++) sum += allSamples[i * info.channels + c];
            mono[i] = sum / info.channels;
        }
        out.samples = std::move(mono);
        out.channels = 1;
    } else {
        out.samples = std::move(allSamples);
    }
    return !out.samples.empty();
}

// ============================================================
// 音频频谱加载
// ============================================================
bool LoadAudioSpectrum(const std::string& filePath, AudioSpectrum& out) {
    WavData wav;
    bool ok = false;

    // 根据扩展名选择解码器
    std::string ext = filePath;
    for (auto& c : ext) c = tolower(c);
    if (ext.find(".wav") != std::string::npos) {
        ok = ParseWav(filePath, wav);
    } else if (ext.find(".mp3") != std::string::npos) {
        ok = ParseMp3(filePath, wav);
    } else if (ext.find(".ogg") != std::string::npos) {
        ok = ParseOgg(filePath, wav);
    }

    if (!ok || wav.samples.empty()) {
        WriteLog("[音频识别] 加载失败: " + filePath);
        return false;
    }

    // 统一重采样到 16kHz 单声道
    const int targetRate = 16000;
    const int fftSize = 2048;
    const int hopSize = 1024;  // 50% 重叠
    const int maxSamples = targetRate * 10; // 最多10秒
    auto resampled = Resample(wav.samples, wav.sampleRate, targetRate, maxSamples);

    if ((int)resampled.size() < fftSize) {
        WriteLog("[音频识别] 音频太短: " + filePath);
        return false;
    }

    // 将整个音频文件分成多帧（50%重叠）
    out.filePath = filePath;
    out.sampleRate = targetRate;
    out.fftSize = fftSize;
    out.hopSize = hopSize;
    out.frames.clear();

    for (int pos = 0; pos + fftSize <= (int)resampled.size(); pos += hopSize) {
        auto spec = ComputeMagnitudeSpectrum(resampled.data() + pos, fftSize, fftSize);
        out.frames.push_back(std::move(spec));
    }

    WriteLog("[音频识别] 加载成功: " + filePath + " 帧数=" + std::to_string(out.frames.size())
             + " 采样率=" + std::to_string(wav.sampleRate)
             + " 样本数=" + std::to_string(wav.samples.size()));
    return true;
}

// ============================================================
// WASAPI 系统音频录制（Loopback）
// ============================================================
struct LoopbackRecorder {
    IAudioClient* pAudioClient = nullptr;
    IAudioCaptureClient* pCaptureClient = nullptr;
    WAVEFORMATEX* pwfx = nullptr;
    bool active = false;

    int GetSampleRate() const { return pwfx ? (int)pwfx->nSamplesPerSec : 0; }

    bool Start() {
        HRESULT hr;
        IMMDeviceEnumerator* pEnumerator = nullptr;
        IMMDevice* pDevice = nullptr;

        hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL,
                             __uuidof(IMMDeviceEnumerator), (void**)&pEnumerator);
        if (FAILED(hr)) return false;

        hr = pEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &pDevice);
        pEnumerator->Release();
        if (FAILED(hr)) return false;

        hr = pDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void**)&pAudioClient);
        pDevice->Release();
        if (FAILED(hr)) return false;

        hr = pAudioClient->GetMixFormat(&pwfx);
        if (FAILED(hr)) return false;

        // 确保是 float 格式
        if (pwfx->wFormatTag != WAVE_FORMAT_IEEE_FLOAT) {
            // 尝试强制 float
            WAVEFORMATEX* pClosest = nullptr;
            hr = pAudioClient->IsFormatSupported(AUDCLNT_SHAREMODE_SHARED,
                                                  pwfx, &pClosest);
            if (pClosest) {
                CoTaskMemFree(pwfx);
                pwfx = pClosest;
            }
        }

        hr = pAudioClient->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                       AUDCLNT_STREAMFLAGS_LOOPBACK,
                                       10000000,  // 1 second buffer
                                       0, pwfx, NULL);
        if (FAILED(hr)) {
            CoTaskMemFree(pwfx); pwfx = nullptr;
            pAudioClient->Release(); pAudioClient = nullptr;
            return false;
        }

        hr = pAudioClient->GetService(__uuidof(IAudioCaptureClient), (void**)&pCaptureClient);
        if (FAILED(hr)) {
            pAudioClient->Release(); pAudioClient = nullptr;
            return false;
        }

        pAudioClient->Start();
        active = true;
        return true;
    }

    // 读取一帧音频，返回单声道 float 采样
    std::vector<float> ReadFrame() {
        std::vector<float> result;
        if (!active || !pCaptureClient) return result;

        UINT32 packetLength = 0;
        pCaptureClient->GetNextPacketSize(&packetLength);
        while (packetLength > 0) {
            BYTE* pData; UINT32 numFramesAvailable;
            DWORD flags;
            pCaptureClient->GetBuffer(&pData, &numFramesAvailable, &flags, NULL, NULL);

            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                int channels = pwfx->nChannels;
                for (UINT32 i = 0; i < numFramesAvailable; i++) {
                    float sum = 0;
                    if (pwfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                        (pwfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
                         pwfx->cbSize >= 22)) {
                        float* fData = (float*)pData;
                        for (int c = 0; c < channels; c++)
                            sum += fData[i * channels + c];
                    } else if (pwfx->wBitsPerSample == 16) {
                        int16_t* sData = (int16_t*)pData;
                        for (int c = 0; c < channels; c++)
                            sum += sData[i * channels + c] / 32768.0f;
                    }
                    result.push_back(sum / channels);
                }
            }
            pCaptureClient->ReleaseBuffer(numFramesAvailable);
            pCaptureClient->GetNextPacketSize(&packetLength);
        }
        return result;
    }

    void Stop() {
        if (pAudioClient) { pAudioClient->Stop(); pAudioClient->Release(); }
        if (pCaptureClient) pCaptureClient->Release();
        if (pwfx) CoTaskMemFree(pwfx);
        pAudioClient = nullptr; pCaptureClient = nullptr; pwfx = nullptr;
        active = false;
    }
};

// ============================================================
// 系统音频检测（滑动窗口多帧匹配）
// ============================================================
bool DetectSystemAudio(const AudioSpectrum& tmpl, float threshold, int listenMs) {
    if (tmpl.frames.empty()) return false;

    LoopbackRecorder recorder;
    if (!recorder.Start()) {
        WriteLog("[音频识别] WASAPI Loopback 启动失败");
        return false;
    }

    const int frameSize = tmpl.fftSize;
    const int hopSize = tmpl.hopSize;
    const int tmplLen = (int)tmpl.frames.size();
    const int targetRate = tmpl.sampleRate; // 16kHz
    const int captureRate = recorder.GetSampleRate(); // 系统采样率 44.1k/48k
    std::vector<float> rawBuffer;   // 原始采样率的缓冲
    std::vector<float> resampBuffer; // 重采样后的缓冲
    bool detected = false;
    int elapsed = 0;
    int frameIntervalMs = 50;
    int bestMatchPct = 0;

    // 环形缓冲：存储最近 tmplLen 帧的频谱
    std::vector<std::vector<float>> liveFrames;
    liveFrames.reserve(tmplLen);

    while (elapsed < listenMs) {
        auto pcm = recorder.ReadFrame();
        rawBuffer.insert(rawBuffer.end(), pcm.begin(), pcm.end());

        // 重采样到 16kHz
        if (captureRate != targetRate && captureRate > 0) {
            double ratio = (double)targetRate / captureRate;
            int outLen = (int)(rawBuffer.size() * ratio);
            int prevLen = (int)resampBuffer.size();
            resampBuffer.resize(outLen);
            for (int i = prevLen; i < outLen; i++) {
                double pos = i / ratio;
                int idx = (int)pos;
                float frac = (float)(pos - idx);
                float a = (idx < (int)rawBuffer.size()) ? rawBuffer[idx] : 0.0f;
                float b = (idx + 1 < (int)rawBuffer.size()) ? rawBuffer[idx + 1] : 0.0f;
                resampBuffer[i] = a + frac * (b - a);
            }
        } else {
            resampBuffer.insert(resampBuffer.end(), pcm.begin(), pcm.end());
        }

        // 按 hopSize 步进生成频谱帧
        while ((int)resampBuffer.size() >= frameSize) {
            auto spec = ComputeMagnitudeSpectrum(resampBuffer.data(), frameSize, frameSize);
            liveFrames.push_back(std::move(spec));

            if ((int)liveFrames.size() > tmplLen) {
                liveFrames.erase(liveFrames.begin());
            }

            if ((int)liveFrames.size() >= tmplLen) {
                float totalSim = 0;
                for (int i = 0; i < tmplLen; i++) {
                    totalSim += CosineSimilarity(tmpl.frames[i], liveFrames[liveFrames.size() - tmplLen + i]);
                }
                float avgSim = totalSim / tmplLen;
                int pct = (int)(avgSim * 100);
                if (pct > bestMatchPct) bestMatchPct = pct;

                if (avgSim >= threshold) {
                    detected = true;
                    break;
                }
            }

            resampBuffer.erase(resampBuffer.begin(), resampBuffer.begin() + hopSize);
            // 同步清理原始缓冲（按比例）
            int rawDrop = (int)(hopSize * (double)captureRate / targetRate);
            if (rawDrop > (int)rawBuffer.size()) rawDrop = (int)rawBuffer.size();
            rawBuffer.erase(rawBuffer.begin(), rawBuffer.begin() + rawDrop);
        }
        if (detected) break;

        Sleep(frameIntervalMs);
        elapsed += frameIntervalMs;
    }

    recorder.Stop();
    WriteLog(std::string("[音频识别] 检测完成: ") + (detected ? "匹配" : "未匹配")
             + " 模板帧数=" + std::to_string(tmplLen)
             + " 最佳相似度=" + std::to_string(bestMatchPct) + "%"
             + " 采集率=" + std::to_string(captureRate) + "Hz"
             + " 监听=" + std::to_string(elapsed) + "ms");
    return detected;
}

// ============================================================
// 列出音频文件
// ============================================================
std::vector<std::string> ListAudioFiles() {
    std::vector<std::string> files;
    std::string dir = GetScriptsPath() + "audios\\";

    // 确保目录存在
    int wlen = MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0);
    std::wstring wdir(wlen > 0 ? wlen - 1 : 0, L'\0');
    if (wlen > 0) MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, &wdir[0], wlen);
    CreateDirectoryW(wdir.c_str(), nullptr);

    // 搜索支持的音频文件
    const char* patterns[] = {"*.wav", "*.mp3", "*.ogg"};
    for (auto& pat : patterns) {
        std::wstring search = wdir;
        int plen = MultiByteToWideChar(CP_UTF8, 0, pat, -1, nullptr, 0);
        std::wstring wpat(plen > 0 ? plen - 1 : 0, L'\0');
        if (plen > 0) MultiByteToWideChar(CP_UTF8, 0, pat, -1, &wpat[0], plen);
        search += wpat;

        WIN32_FIND_DATAW fd;
        HANDLE hFind = FindFirstFileW(search.c_str(), &fd);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                int nlen = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, nullptr, 0, nullptr, nullptr);
                if (nlen > 0) {
                    std::string name(nlen - 1, '\0');
                    WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, &name[0], nlen, nullptr, nullptr);
                    files.push_back(name);
                }
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}
