// track.cpp — 音轨实现
#include "track.h"

#include <cstring>

#include "effects.h"

namespace daw {

Track::Track(int32_t id, const std::string& name, uint32_t color)
    : id_(id), name_(name), color_(color) {}

std::string Track::Name() {
    std::lock_guard<std::mutex> lk(metaMutex_);
    return name_;
}

void Track::SetName(const std::string& name) {
    std::lock_guard<std::mutex> lk(metaMutex_);
    name_ = name;
}

uint32_t Track::Color() {
    std::lock_guard<std::mutex> lk(metaMutex_);
    return color_;
}

void Track::SetColor(uint32_t color) {
    std::lock_guard<std::mutex> lk(metaMutex_);
    color_ = color;
}

bool Track::Mute() {
    std::lock_guard<std::mutex> lk(metaMutex_);
    return mute_;
}

void Track::SetMute(bool m) {
    std::lock_guard<std::mutex> lk(metaMutex_);
    mute_ = m;
}

bool Track::Solo() {
    std::lock_guard<std::mutex> lk(metaMutex_);
    return solo_;
}

void Track::SetSolo(bool s) {
    std::lock_guard<std::mutex> lk(metaMutex_);
    solo_ = s;
}

TrackPlayMode Track::PlayMode() {
    std::lock_guard<std::mutex> lk(metaMutex_);
    return playMode_;
}

void Track::SetPlayMode(TrackPlayMode mode) {
    std::lock_guard<std::mutex> lk(metaMutex_);
    playMode_ = mode;
}

EffectSettings Track::EffectSnapshot() {
    std::lock_guard<std::mutex> lk(metaMutex_);
    return settingsSnapshot_;
}

void Track::SetEffectSettings(const EffectSettings& settings) {
    std::lock_guard<std::mutex> lk(metaMutex_);
    settingsSnapshot_ = settings;
}

void Track::AppendInterleaved(const float* interleaved, int64_t frames) {
    // 【性能关键】libc++ 的 reserve(n) 是精确分配：旧的"每次 reserve(size+frames)"
    // 会让 capacity 恒等于 size，采集回调每 10ms 都触发整段缓冲重分配+全量拷贝，
    // 录音越长拷贝越慢（60s 录音每秒 >700MB 拷贝流量），且旧代码该拷贝发生在
    // engineMutex_ 内，直接拖垮渲染回调 → 播放头（UI 计时）持续落后墙钟。
    // 修复：容量不足时按大块（60s）跳跃增长，把重分配频率降到分钟级。
    const size_t need = left_.size() + static_cast<size_t>(frames);
    if (need > left_.capacity()) {
        const size_t chunk = static_cast<size_t>(kSampleRate) * 60; // 60s
        const size_t want = need > left_.capacity() + chunk ? need : left_.capacity() + chunk;
        left_.reserve(want);
        right_.reserve(want);
    }
    for (int64_t i = 0; i < frames; ++i) {
        left_.push_back(interleaved[i * 2]);
        right_.push_back(interleaved[i * 2 + 1]);
    }
}

void Track::ReserveFrames(int64_t frames) {
    left_.reserve(static_cast<size_t>(frames));
    right_.reserve(static_cast<size_t>(frames));
}

void Track::ClearAndPad(int64_t headFrames) {
    left_.clear();
    right_.clear();
    if (headFrames > 0) {
        left_.resize(static_cast<size_t>(headFrames), 0.0f);
        right_.resize(static_cast<size_t>(headFrames), 0.0f);
    }
}

// ---------------- 异步扩容（三段式） ----------------
// 设计见 docs/plan/实施中/录音计时漂移修复-监听开关-删除音轨-实施计划.md：
// 大块 memmove（随录音时长线性变长，60s≈124ms / 300s≈387ms）绝不能发生在音频回调，
// worker 在 Phase2 无锁拷贝，采集回调仅在 Phase1/Phase3 被阻塞 µs 级。

int64_t Track::CapacityLeft(std::mutex& m) const {
    std::lock_guard<std::mutex> lk(m);
    return static_cast<int64_t>(left_.capacity()) - static_cast<int64_t>(left_.size());
}

int64_t Track::GrowBegin(std::mutex& m, int64_t headroomFrames) {
    std::lock_guard<std::mutex> lk(m);
    if (growFrom_ >= 0) {
        return growFrom_; // 防御：已有在途扩容，沿用原起点
    }
    const int64_t left =
        static_cast<int64_t>(left_.capacity()) - static_cast<int64_t>(left_.size());
    if (left < headroomFrames) {
        // worker 迟到兜底：锁内扩容（等价旧路径，正确性优先，正常情况下不会走到）
        const size_t want = left_.size() + static_cast<size_t>(kSampleRate) * 60;
        left_.reserve(want);
        right_.reserve(want);
    }
    growFrom_ = static_cast<int64_t>(left_.size());
    return growFrom_;
}

void Track::GrowCopyPrefix(float* dstL, float* dstR) const {
    // 无锁读取 [0, growFrom_)：该区间已被冻结（追加只发生在其后），且 Phase1 已
    // 确保余量充足（push_back 不会重分配、区间内存稳定不漂移）
    const size_t n = static_cast<size_t>(growFrom_);
    if (n == 0) {
        return;
    }
    std::memcpy(dstL, left_.data(), n * sizeof(float));
    std::memcpy(dstR, right_.data(), n * sizeof(float));
}

int64_t Track::GrowCommit(std::mutex& m, std::vector<float>&& newL,
                          std::vector<float>&& newR) {
    std::lock_guard<std::mutex> lk(m);
    const size_t n = left_.size();
    const size_t n0 = static_cast<size_t>(growFrom_);
    if (growFrom_ >= 0 && newL.capacity() >= n && newR.capacity() >= n) {
        // 【关键 1】resize 到真实帧数再交换：vector::swap 连 size 一起换，若保留
        // target 大小的 size，音轨帧数会瞬间"虚涨"几十秒全零 padding（时间轴
        // 污染），且 size==capacity 会让下一次追加立即触发锁内兜底扩容（真机
        // 实测 capMax 318ms、underrun +57、lag 步进 +280ms 的根因）。
        // resize 只增长 [n0, n) 一小段（通常几十 KB），前缀已由 Phase2 拷入。
        newL.resize(n);
        newR.resize(n);
        // 补拷尾部（Begin 之后新追加的少量帧）
        std::memcpy(newL.data() + n0, left_.data() + n0, (n - n0) * sizeof(float));
        std::memcpy(newR.data() + n0, right_.data() + n0, (n - n0) * sizeof(float));
        left_.swap(newL);
        right_.swap(newR);
    }
    growFrom_ = -1;
    return static_cast<int64_t>(left_.capacity());
}

bool Track::ReadFrame(int64_t idx, float& l, float& r) {
    const int64_t n = static_cast<int64_t>(left_.size());
    if (n <= 0) {
        return false;
    }
    TrackPlayMode mode = PlayMode();
    if (idx >= n) {
        if (mode == TrackPlayMode::kLoop) {
            idx %= n;
        } else {
            return false; // 播放完毕
        }
    }
    l = left_[static_cast<size_t>(idx)];
    r = right_[static_cast<size_t>(idx)];
    return true;
}

int32_t Track::MixInto(int64_t startIdx, int32_t frames, TrackPlayMode mode,
                       float* mixL, float* mixR) {
    const int64_t n = static_cast<int64_t>(left_.size());
    if (n <= 0) {
        return 0;
    }
    int32_t audible = 0;
    for (int32_t i = 0; i < frames; ++i) {
        int64_t idx = startIdx + i;
        if (idx >= n) {
            if (mode != TrackPlayMode::kLoop) {
                break; // 本轨播放完毕，剩余帧无声
            }
            idx %= n;
        }
        mixL[i] += left_[static_cast<size_t>(idx)];
        mixR[i] += right_[static_cast<size_t>(idx)];
        audible++;
    }
    return audible;
}

} // namespace daw
