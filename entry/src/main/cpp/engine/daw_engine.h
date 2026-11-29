// daw_engine.h — 多轨录音引擎（OHAudio native）
#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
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
    // 删除音轨（录音中拒绝：与采集回调存在生命周期竞态）
    bool DeleteTrack(int32_t id);

    // ---- 节拍器 ----
    void SetMetronome(bool enabled, double bpm);

    // ---- 录音监听 ----
    // 默认关闭：内置麦克风+扬声器外放监听会回授啸叫，由设置页开关控制
    void SetMonitorEnabled(bool enabled);
    bool MonitorEnabled() const { return monitorEnabled_.load(); }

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
    std::mutex recMutex_;        // 录音轨 PCM 追加专用锁（采集回调持有，与渲染锁解耦，
                                 // 扩容 memmove 停顿不阻塞渲染线程）
    std::atomic<bool> ioBusy_{false}; // 持久化期间渲染输出静音
    std::atomic<bool> captureInCb_{false}; // 采集回调在途标记（DeleteTrack 互斥用）
    std::atomic<bool> growBusy_{false}; // 扩容大拷贝在途（DeleteTrack/LoadProject 互斥用）

    std::vector<Track*> tracks_;
    int32_t nextTrackId_ = 0;
    std::atomic<int32_t> recordingTrackId_{-1};
    std::atomic<Track*> recTrack_{nullptr}; // 录音轨指针缓存：StartRecording 时设置、
                                            // TeardownCapturer join 后清除，采集回调免锁查找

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
    std::atomic<bool> monitorEnabled_{false}; // 录音监听总开关（默认关，设置页控制）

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

    // ---- 录音性能自检（常驻调试：录音期间每 3s 汇总一次，tag DawEngine "perf:"）----
    std::atomic<int64_t> perfStartHead_{0};  // 录音起始播放头（帧）
    std::atomic<int64_t> perfStartMs_{0};    // 录音起始 steady_clock 毫秒
    std::atomic<int64_t> perfCbCount_{0};    // 采集回调计数
    std::atomic<int32_t> perfMixMaxUs_{0};   // 渲染单回调耗时峰值（µs）
    std::atomic<int32_t> perfCapMaxUs_{0};   // 采集追加单次耗时峰值（µs）
    std::atomic<uint32_t> perfLastUnder_{0}; // 上次汇总时的渲染欠载计数
    std::atomic<uint32_t> perfLastOver_{0};  // 上次汇总时的采集过载计数
    void PerfStart(int64_t head);
    void PerfReport();

    // ---- 录音扩容 worker：把随录音时长线性变长的大块 memmove 移出音频回调 ----
    // 真机实测（nova 12 Ultra）：扩容停顿 60s≈124ms / 120s≈328ms / 300s≈387ms，
    // 均发生在采集回调内 → 采集丢帧 + 经 GetTracks(engine→rec 锁序) 连带阻塞渲染。
    std::thread growWorker_;
    std::atomic<bool> growQuit_{false};
    void GrowLoop();
    void AsyncGrowOnce(Track* t);
};

} // namespace daw
