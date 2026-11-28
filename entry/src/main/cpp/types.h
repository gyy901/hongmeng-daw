// types.h — 引擎公共类型与常量
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace daw {

// 音频格式常量：48kHz 立体声 float32
constexpr int32_t kSampleRate = 48000;
constexpr int32_t kChannels = 2;
// 渲染/采集回调帧大小（10ms @48k）
constexpr int32_t kCallbackFrames = 480;
// 监听 FIFO 容量（帧），约 340ms
constexpr int32_t kMonitorFifoFrames = 16384;

// 走带状态
enum class TransportState : int32_t {
    kStopped = 0,   // 停止（播放头停在原地/0）
    kPlaying = 1,   // 播放中
    kRecording = 2, // 录音中（同时回放其它轨）
    kPaused = 3,    // 暂停（可能是播放暂停，也可能是录音暂停=录音已提交）
};

// 音轨播放模式
enum class TrackPlayMode : int32_t {
    kPlayThrough = 0, // 按音轨长度播放：放完即无声
    kLoop = 1,        // 循环播放：放完从头循环
};

// 效果器类型（顺序即处理顺序）
enum class EffectType : int32_t {
    kCompressor = 0,
    kDistortion = 1,
    kChorus = 2,
    kReverb = 3,
};
constexpr int32_t kEffectTypeCount = 4;

// 压缩器参数
struct CompressorParams {
    float thresholdDb = -24.0f; // -60 ~ 0
    float ratio = 4.0f;         // 1 ~ 20
    float makeupDb = 3.0f;      // 0 ~ 24
};
// 失真参数
struct DistortionParams {
    float drive = 0.30f; // 0 ~ 1
    float mix = 1.0f;    // 0 ~ 1 干湿
};
// Chorus 参数
struct ChorusParams {
    float rate = 0.6f;   // Hz 0.1 ~ 5
    float depth = 0.5f;  // 0 ~ 1
    float mix = 0.35f;   // 0 ~ 1
};
// Reverb 参数
struct ReverbParams {
    float room = 0.55f;  // 0 ~ 1 房间大小（反馈强度）
    float damp = 0.25f;  // 0 ~ 1 阻尼
    float mix = 0.30f;   // 0 ~ 1 干湿
};

// 单轨效果链设置（是否启用 + 各效果参数）
struct EffectSettings {
    bool enabled[kEffectTypeCount] = {false, false, false, false};
    CompressorParams comp;
    DistortionParams dist;
    ChorusParams chorus;
    ReverbParams reverb;
};

// 音轨元数据快照（供 NAPI/UI 使用）
struct TrackMeta {
    int32_t id = 0;
    std::string name;
    uint32_t color = 0xFF3D6AFF; // ARGB
    bool mute = false;
    bool solo = false;
    TrackPlayMode playMode = TrackPlayMode::kPlayThrough;
    int64_t frames = 0;      // 缓冲帧数
    double durationSec = 0.0;
    EffectSettings fx;
};

// 走带状态快照
struct TransportInfo {
    TransportState state = TransportState::kStopped;
    double positionSec = 0.0;
    double durationSec = 0.0;
    int32_t recordingTrackId = -1;
};

} // namespace daw
