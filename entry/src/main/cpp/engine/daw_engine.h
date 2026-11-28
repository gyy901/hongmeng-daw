// daw_engine.h — 多轨录音引擎（OHAudio native）
#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "ohaudio/native_audiocapturer.h"
#include "ohaudio/native_audiorenderer.h"
#include "ohaudio/native_audiostreambuilder.h"

#include "ring_buffer.h"
#include "track.h"
#include "types.h"

namespace daw {

class Engine {
public:
    static Engine& Instance();

    // 初始化（filesDir 用于项目持久化目录）；成功返回 true
    bool Init(const std::string& filesDir);
    void Shutdown();

    // ---- 走带控制 ----
    // trackId < 0 或越界 → 新建音轨录音；否则重录指定音轨
    bool StartRecording(int32_t trackId);
    void StopRecording(); // 结束录音并提交音轨（进入暂停态）
    void Play();          // 停止/暂停 → 播放
    void Pause();         // 播放/录音 → 暂停（录音暂停=提交录音）
    void Stop();          // 全停并回零
    void Seek(double sec);

    TransportInfo GetTransport();
    std::vector<TrackMeta> GetTracks();

    // ---- 音轨属性 ----
    bool SetTrackName(int32_t id, const std::string& name);
    bool SetTrackColor(int32_t id, uint32_t color);
    bool SetTrackMute(int32_t id, bool mute);
    bool SetTrackSolo(int32_t id, bool solo);
    bool SetTrackLoop(int32_t id, bool loop);
    bool SetTrackEffect(int32_t id, int32_t effectType, bool enabled,
                        const EffectSettings* settingsAll /*可空：只改开关*/);

    // ---- 节拍器 ----
    void SetMetronome(bool enabled, double bpm);

    // ---- 项目持久化 ----
    bool SaveProject();
    bool LoadProject();
    std::string GetLastError();

private:
    bool LoadProjectLocked(); // Init 内已持锁时复用

private:
    Engine() = default;
    ~Engine() = default;

    // OHAudio 回调（静态 → 转发到实例）
    static OH_AudioData_Callback_Result OnRenderWrite(OH_AudioRenderer* renderer,
                                                      void* userData, void* audioData,
                                                      int32_t audioDataSize);
    static void OnCapturerRead(OH_AudioCapturer* capturer, void* userData,
                               void* audioData, int32_t audioDataSize);
    static void OnRenderInterrupt(OH_AudioRenderer* renderer, void* userData,
                                  OH_AudioInterrupt_ForceType type,
                                  OH_AudioInterrupt_Hint hint);
    static void OnRenderError(OH_AudioRenderer* renderer, void* userData,
                              OH_AudioStream_Result error);
    static void OnCapturerError(OH_AudioCapturer* capturer, void* userData,
                                OH_AudioStream_Result error);

    bool SetupRenderer();
    bool SetupCapturer();
    void TeardownCapturer();
    void MetronomeClick(int64_t frameAbs, float& l, float& r);
    double GetBpm() const { return bpm_; }

    std::mutex engineMutex_;     // 控制面互斥（UI/NAPI 调用 + 渲染快照）
    std::atomic<bool> ioBusy_{false}; // 持久化期间渲染输出静音

    std::vector<Track*> tracks_;
    int32_t nextTrackId_ = 0;
    std::atomic<int32_t> recordingTrackId_{-1};

    // 走带
    std::atomic<TransportState> state_{TransportState::kStopped};
    std::atomic<double> playheadFrames_{0.0}; // 渲染线程独写 + 控制线程 seek
    int64_t MasterDurationFrames();

    // 节拍器
    std::atomic<bool> metronomeOn_{false};
    std::atomic<double> bpm_{120.0};
    int64_t lastClickBeat_ = -1;  // 渲染线程内
    int64_t clickStartFrame_ = -1;
    bool clickIsAccent_ = false;

    // 监听 FIFO
    StereoRingBuffer monitorFifo_;

    // OHAudio 句柄
    OH_AudioRenderer* renderer_ = nullptr;
    OH_AudioCapturer* capturer_ = nullptr;

    // 工作缓冲（渲染线程私有，避免回调内分配）
    std::vector<float> mixL_, mixR_;          // 主混音
    std::vector<float> trackTmpL_, trackTmpR_; // 单轨效果处理临时
    std::vector<float> monitorBuf_;            // 监听 FIFO 读出（交错）
    std::vector<float> monitorProcL_, monitorProcR_; // 监听效果处理临时

    std::string filesDir_;
    std::string lastError_;

    // 混音一帧块（渲染线程内联逻辑）
    void RenderBlock(float* interleaved, int32_t frames);
};

} // namespace daw
