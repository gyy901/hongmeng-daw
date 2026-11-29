// track.h — 音轨：缓冲 + 元数据 + 效果链
#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "types.h"

namespace daw {

class EffectChain;

class Track {
public:
    Track(int32_t id, const std::string& name, uint32_t color);

    // ---- 元数据（UI 线程写，渲染线程读，metaMutex 保护）----
    int32_t Id() const { return id_; }
    std::string Name();
    void SetName(const std::string& name);
    uint32_t Color();
    void SetColor(uint32_t color);
    bool Mute();
    void SetMute(bool m);
    bool Solo();
    void SetSolo(bool s);
    TrackPlayMode PlayMode();
    void SetPlayMode(TrackPlayMode mode);
    EffectSettings EffectSnapshot();

    // 修改效果设置（control 线程持有引擎锁时调用）
    void SetEffectSettings(const EffectSettings& settings);

    // ---- 缓冲（录音线程写 / 渲染线程读；录音轨不参与回放混音，天然无并发读）----
    int64_t Frames() const { return left_.size(); }
    double DurationSec() const { return static_cast<double>(left_.size()) / kSampleRate; }

    // 追加一帧（交错立体声输入）
    void AppendInterleaved(const float* interleaved, int64_t frames);
    // 预留 frames 帧容量（项目加载前调用，避免向量反复重分配）
    void ReserveFrames(int64_t frames);

    // ---- 异步扩容（录音扩容 worker 专用，三段式：大拷贝不持锁，不阻塞音频回调）----
    // 写余量帧数（持 m 锁读取）
    int64_t CapacityLeft(std::mutex& m) const;
    // 单通道容量（帧）
    int64_t ChannelCapacity() const { return static_cast<int64_t>(left_.capacity()); }
    // Phase1（持 m 锁）：确保写余量 ≥ headroomFrames（不触发重分配），冻结前缀拷贝起点
    int64_t GrowBegin(std::mutex& m, int64_t headroomFrames);
    // Phase2（无锁！仅 worker 在 Begin→Commit 之间调用）：拷贝 [0, 起点) 到 dst
    void GrowCopyPrefix(float* dstL, float* dstR) const;
    // Phase3（持 m 锁）：拷尾 [起点, 末尾) 进新缓冲并交换；返回新容量（帧）
    int64_t GrowCommit(std::mutex& m, std::vector<float>&& newL, std::vector<float>&& newR);
    // 清空并在开头补静音到 headFrames（重录/新轨对齐播放头用）
    void ClearAndPad(int64_t headFrames);
    // 读取一帧（播放线程）：idx 越界时按播放模式返回
    // 返回 false 表示该帧无声音（播放完毕且非循环）
    bool ReadFrame(int64_t idx, float& l, float& r);
    // 直接读一帧通道（仅停止态/持久化时使用）
    float Channel(int64_t idx, int ch) const {
        return ch == 0 ? left_[static_cast<size_t>(idx)]
                       : right_[static_cast<size_t>(idx)];
    }
    // 将本轨从 startIdx 开始的 frames 帧累加进 mixL/mixR（播放线程调用）
    // mode 由调用方一次性读取；返回实际出声帧数（0 表示整段无声）
    int32_t MixInto(int64_t startIdx, int32_t frames, TrackPlayMode mode,
                    float* mixL, float* mixR);

    // 序列化（control 线程）
    void Serialize(std::vector<uint8_t>& out);
    static bool Deserialize(const std::vector<uint8_t>& buf, size_t& pos,
                            int32_t id, Track& out);

private:
    int32_t id_;
    std::string name_;
    uint32_t color_;
    bool mute_ = false;
    bool solo_ = false;
    TrackPlayMode playMode_ = TrackPlayMode::kPlayThrough;
    std::mutex metaMutex_;

public:
    // 效果链（渲染线程独占调用 Process；参数由 control 线程在引擎锁内修改）
    EffectChain* fx = nullptr;

private:
    EffectSettings settingsSnapshot_;
    std::vector<float> left_;
    std::vector<float> right_;
    int64_t growFrom_ = -1; // 异步扩容冻结的拷贝起点；<0 表示无在途扩容
};

} // namespace daw
