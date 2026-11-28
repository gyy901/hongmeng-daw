// effects.cpp — 效果链实现
#include "effects.h"

#include <algorithm>
#include <cmath>

namespace daw {

namespace {
constexpr double kPi = 3.14159265358979323846;
inline float DbToLin(float db) {
    return std::pow(10.0f, db / 20.0f);
}
inline float Clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
} // namespace

EffectChain::EffectChain() {
    EffectSettings defaults;
    ApplySettings(defaults);

    // Reverb 梳状滤波器：经典 Schroeder 延迟（@44.1k），按 48k 缩放
    const int combLens441[4] = {1116, 1188, 1277, 1355};
    const float scale = kSampleRate / 44100.0f;
    for (int i = 0; i < 4; ++i) {
        int len = static_cast<int>(combLens441[i] * scale);
        combL_[i].buf.assign(len, 0.0f);
        combR_[i].buf.assign(len, 0.0f);
    }
}

void EffectChain::ApplySettings(const EffectSettings& settings) {
    settings_ = settings;
    // 压缩器派生参数
    float ratio = settings.comp.ratio;
    if (ratio < 1.0f) {
        ratio = 1.0f;
    }
    compGainSlope_ = 1.0f - 1.0f / ratio;
    compThresholdLin_ = DbToLin(settings.comp.thresholdDb);
    compMakeupLin_ = DbToLin(settings.comp.makeupDb);
    // attack 5ms / release 150ms 的一阶平滑系数
    compAttackCoef_ = std::exp(-1.0f / (0.005f * kSampleRate));
    compReleaseCoef_ = std::exp(-1.0f / (0.150f * kSampleRate));
}

float EffectChain::ReverbComb(float in, Comb& comb, float feedback, float damp) {
    float out = comb.buf[comb.idx];
    comb.filterStore = out * (1.0f - damp) + comb.filterStore * damp;
    comb.buf[comb.idx] = in + comb.filterStore * feedback;
    if (++comb.idx >= static_cast<int>(comb.buf.size())) {
        comb.idx = 0;
    }
    return out;
}

float EffectChain::ReverbAllpass(float in, float* buf, int len, int& idx) {
    float bufOut = buf[idx];
    float out = -in + bufOut;
    buf[idx] = in + bufOut * 0.5f;
    if (++idx >= len) {
        idx = 0;
    }
    return out;
}

void EffectChain::Process(float* left, float* right, int32_t frames) {
    const bool* en = settings_.enabled;

    // 1) 压缩器（立体声联动，取双声道峰值包络）
    if (en[static_cast<int>(EffectType::kCompressor)]) {
        const float atk = compAttackCoef_;
        const float rel = compReleaseCoef_;
        for (int32_t i = 0; i < frames; ++i) {
            float absMax = std::max(std::fabs(left[i]), std::fabs(right[i]));
            float env = compEnvelope_;
            float target = (absMax > compThresholdLin_) ? absMax : 1.0f;
            float coef = (absMax > env) ? atk : rel;
            env = target * (1.0f - coef) + env * coef;
            compEnvelope_ = env;
            float gain = 1.0f;
            if (env > compThresholdLin_) {
                // dB 域线性折线增益
                float envDb = 20.0f * std::log10(env + 1e-9f);
                float overDb = envDb - settings_.comp.thresholdDb;
                float outDb = envDb - overDb * compGainSlope_;
                gain = DbToLin(outDb) / env;
            }
            gain *= compMakeupLin_;
            left[i] *= gain;
            right[i] *= gain;
        }
    }

    // 2) 失真（tanh 软削波）
    if (en[static_cast<int>(EffectType::kDistortion)]) {
        const float drive = Clamp01(settings_.dist.drive);
        const float mix = Clamp01(settings_.dist.mix);
        const float g = 1.0f + 19.0f * drive * drive;
        const float norm = 0.9f / std::tanh(g);
        for (int32_t i = 0; i < frames; ++i) {
            float wetL = std::tanh(left[i] * g) * norm;
            float wetR = std::tanh(right[i] * g) * norm;
            left[i] = left[i] * (1.0f - mix) + wetL * mix;
            right[i] = right[i] * (1.0f - mix) + wetR * mix;
        }
    }

    // 3) Chorus（双抽头调制延迟，L/R 反相 LFO）
    if (en[static_cast<int>(EffectType::kChorus)]) {
        const float rate = settings_.chorus.rate;
        const float depth = Clamp01(settings_.chorus.depth);
        const float mix = Clamp01(settings_.chorus.mix);
        const double phaseInc = static_cast<double>(rate) / kSampleRate;
        const float baseDelay = 0.012f * kSampleRate; // 12ms
        const float depthSamples = 0.006f * kSampleRate * depth; // 6ms * depth
        for (int32_t i = 0; i < frames; ++i) {
            chorusBufL_[chorusWriteIdx_] = left[i];
            chorusBufR_[chorusWriteIdx_] = right[i];
            double phase = chorusPhase_;
            double s1 = sin(2.0 * kPi * phase);
            double s2 = sin(2.0 * kPi * phase + kPi);
            float dl = baseDelay + 0.5f * depthSamples * static_cast<float>(s1 + 1.0);
            float dr = baseDelay + 0.5f * depthSamples * static_cast<float>(s2 + 1.0);
            float rpL = static_cast<float>(chorusWriteIdx_) - dl;
            float rpR = static_cast<float>(chorusWriteIdx_) - dr;
            rpL = (rpL < 0) ? rpL + kChorusDelayMax : rpL;
            rpR = (rpR < 0) ? rpR + kChorusDelayMax : rpR;
            int i0L = static_cast<int>(rpL) % kChorusDelayMax;
            int i1L = (i0L + 1) % kChorusDelayMax;
            int i0R = static_cast<int>(rpR) % kChorusDelayMax;
            int i1R = (i0R + 1) % kChorusDelayMax;
            float frL = rpL - static_cast<int>(rpL);
            float frR = rpR - static_cast<int>(rpR);
            float wetL = chorusBufL_[i0L] * (1.0f - frL) + chorusBufL_[i1L] * frL;
            float wetR = chorusBufR_[i0R] * (1.0f - frR) + chorusBufR_[i1R] * frR;
            left[i] = left[i] * (1.0f - mix * 0.5f) + wetL * mix;
            right[i] = right[i] * (1.0f - mix * 0.5f) + wetR * mix;
            chorusPhase_ += phaseInc;
            if (chorusPhase_ >= 1.0) {
                chorusPhase_ -= 1.0;
            }
            chorusWriteIdx_ = (chorusWriteIdx_ + 1) % kChorusDelayMax;
        }
    }

    // 4) Reverb（Schroeder 并联梳状 + 串联全通）
    if (en[static_cast<int>(EffectType::kReverb)]) {
        const float room = 0.5f + 0.35f * Clamp01(settings_.reverb.room);
        const float damp = 0.1f + 0.6f * Clamp01(settings_.reverb.damp);
        const float mix = Clamp01(settings_.reverb.mix);
        for (int32_t i = 0; i < frames; ++i) {
            float outL = 0.0f;
            float outR = 0.0f;
            for (int c = 0; c < 4; ++c) {
                outL += ReverbComb(left[i], combL_[c], room, damp);
                outR += ReverbComb(right[i], combR_[c], room, damp);
            }
            outL *= 0.25f;
            outR *= 0.25f;
            outL = ReverbAllpass(outL, allpass1L_, kAllpassLen1, ap1Idx_);
            outR = ReverbAllpass(outR, allpass1R_, kAllpassLen1, ap1Idx_);
            outL = ReverbAllpass(outL, allpass2L_, kAllpassLen2, ap2Idx_);
            outR = ReverbAllpass(outR, allpass2R_, kAllpassLen2, ap2Idx_);
            left[i] = left[i] * (1.0f - mix) + outL * mix;
            right[i] = right[i] * (1.0f - mix) + outR * mix;
        }
    }
}

} // namespace daw
