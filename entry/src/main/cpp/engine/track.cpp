// track.cpp — 音轨实现
#include "track.h"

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
    left_.reserve(left_.size() + static_cast<size_t>(frames));
    right_.reserve(right_.size() + static_cast<size_t>(frames));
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
