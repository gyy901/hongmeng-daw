// effects.h — 效果链：压缩 / 失真 / Chorus / Reverb
#pragma once

#include "types.h"

namespace daw {

class EffectChain {
public:
    EffectChain();

    // 由 control 线程在引擎锁内调用
    void ApplySettings(const EffectSettings& settings);

    // 渲染线程调用：就地处理 L/R 各 frames 个采样
    void Process(float* left, float* right, int32_t frames);

private:
    EffectSettings settings_;

    // ---- 压缩器状态 ----
    float compEnvelope_ = 0.0f; // 平滑后的增益
    // 包络系数（随参数重算）
    float compAttackCoef_ = 0.0f;
    float compReleaseCoef_ = 0.0f;

    // ---- Chorus 状态 ----
    double chorusPhase_ = 0.0; // 0 ~ 1
    // 延迟线（48k，最长 30ms → 1440 帧，留余量）
    static constexpr int kChorusDelayMax = 2048;
    float chorusBufL_[kChorusDelayMax] = {0.0f};
    float chorusBufR_[kChorusDelayMax] = {0.0f};
    int chorusWriteIdx_ = 0;

    // ---- Reverb 状态（Schroeder：4 梳状 + 2 全通）----
    struct Comb {
        std::vector<float> buf;
        int idx = 0;
        float filterStore = 0.0f;
    };
    Comb combL_[4];
    Comb combR_[4];
    static constexpr int kAllpassLen1 = 347;
    static constexpr int kAllpassLen2 = 113;
    float allpass1L_[kAllpassLen1] = {0.0f};
    float allpass1R_[kAllpassLen1] = {0.0f};
    float allpass2L_[kAllpassLen2] = {0.0f};
    float allpass2R_[kAllpassLen2] = {0.0f};
    int ap1Idx_ = 0;
    int ap2Idx_ = 0;

    float ReverbComb(float in, Comb& comb, float feedback, float damp);
    float ReverbAllpass(float in, float* buf, int len, int& idx);

    // 参数派生缓存
    float compGainSlope_ = 0.0f; // (1 - 1/ratio)
    float compThresholdLin_ = 0.0f;
    float compMakeupLin_ = 1.0f;
};

} // namespace daw
