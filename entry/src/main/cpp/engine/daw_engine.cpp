// daw_engine.cpp — 多轨录音引擎实现
#include "daw_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sys/stat.h>

#include <hilog/log.h>

#include "effects.h"

namespace daw {

#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0x3200
#define LOG_TAG "DawEngine"
#define ENGINE_LOG(...) OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG, __VA_ARGS__)

namespace {
constexpr double kPi = 3.14159265358979323846;

// 序列化常量
constexpr uint32_t kProjectMagic = 0x57414444; // "DAWD"
constexpr uint32_t kProjectVersion = 1;
constexpr int kFxParamCount = 12; // 每轨效果参数个数

void PackFx(const EffectSettings& s, float* out) {
    const float p[kFxParamCount] = {
        s.comp.thresholdDb, s.comp.ratio, s.comp.makeupDb,
        s.dist.drive, s.dist.mix,
        s.chorus.rate, s.chorus.depth, s.chorus.mix,
        s.reverb.room, s.reverb.damp, s.reverb.mix,
        0.0f};
    std::memcpy(out, p, sizeof(float) * kFxParamCount);
}

void UnpackFx(const float* in, EffectSettings& s) {
    s.comp.thresholdDb = in[0];
    s.comp.ratio = in[1];
    s.comp.makeupDb = in[2];
    s.dist.drive = in[3];
    s.dist.mix = in[4];
    s.chorus.rate = in[5];
    s.chorus.depth = in[6];
    s.chorus.mix = in[7];
    s.reverb.room = in[8];
    s.reverb.damp = in[9];
    s.reverb.mix = in[10];
}

void AppendU32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
    }
}
void AppendI64(std::vector<uint8_t>& out, int64_t v) {
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
    }
}
void AppendF32(std::vector<uint8_t>& out, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    AppendU32(out, bits);
}
void AppendStr(std::vector<uint8_t>& out, const std::string& s) {
    AppendU32(out, static_cast<uint32_t>(s.size()));
    for (char c : s) {
        out.push_back(static_cast<uint8_t>(c));
    }
}

struct Reader {
    const std::vector<uint8_t>& b;
    size_t pos = 0;
    bool ok = true;
    uint32_t U32() {
        if (pos + 4 > b.size()) { ok = false; return 0; }
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            v |= static_cast<uint32_t>(b[pos + i]) << (i * 8);
        }
        pos += 4;
        return v;
    }
    int64_t I64() {
        if (pos + 8 > b.size()) { ok = false; return 0; }
        int64_t v = 0;
        for (int i = 0; i < 8; ++i) {
            v |= static_cast<int64_t>(static_cast<uint8_t>(b[pos + i])) << (i * 8);
        }
        pos += 8;
        return v;
    }
    float F32() {
        uint32_t bits = U32();
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }
    std::string Str() {
        uint32_t n = U32();
        if (!ok || pos + n > b.size()) { ok = false; return ""; }
        std::string s(reinterpret_cast<const char*>(&b[pos]), n);
        pos += n;
        return s;
    }
};

Track* FindTrackLocked(std::vector<Track*>& tracks, int32_t id) {
    for (Track* t : tracks) {
        if (t->Id() == id) {
            return t;
        }
    }
    return nullptr;
}

int64_t ElapsedMs(const std::chrono::steady_clock::time_point& start) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start)
        .count();
}

int64_t SteadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

int32_t ElapsedUs(const std::chrono::steady_clock::time_point& start) {
    return static_cast<int32_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                    std::chrono::steady_clock::now() - start)
                                    .count());
}

// 原子取最大（回调耗时峰值统计，非精确竞争安全即可）
void UpdateMaxUs(std::atomic<int32_t>& slot, int32_t us) {
    int32_t cur = slot.load(std::memory_order_relaxed);
    while (us > cur &&
           !slot.compare_exchange_weak(cur, us, std::memory_order_relaxed)) {
    }
}
} // namespace

Engine& Engine::Instance() {
    static Engine inst;
    return inst;
}

bool Engine::Init(const std::string& filesDir) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    if (renderer_ != nullptr) {
        return true; // 已初始化
    }
    filesDir_ = filesDir;
    lastError_.clear();
    monitorFifo_.Init(kMonitorFifoFrames);
    mixL_.assign(kCallbackFrames, 0.0f);
    mixR_.assign(kCallbackFrames, 0.0f);
    trackTmpL_.assign(kCallbackFrames, 0.0f);
    trackTmpR_.assign(kCallbackFrames, 0.0f);
    monitorBuf_.assign(kCallbackFrames * 2, 0.0f);
    monitorProcL_.assign(kCallbackFrames, 0.0f);
    monitorProcR_.assign(kCallbackFrames, 0.0f);

    if (!SetupRenderer()) {
        ENGINE_LOG("Init: renderer setup failed: %{public}s", lastError_.c_str());
        return false;
    }
    // 常开渲染流（停止/暂停态输出静音），保证低延迟与监听就绪
    OH_AudioStream_Result r = OH_AudioRenderer_Start(renderer_);
    ENGINE_LOG("Init: renderer start %{public}d", static_cast<int>(r));

    LoadProjectLocked(); // 尽力恢复上次项目（已在引擎锁内）
    ENGINE_LOG("Init ok, tracks=%{public}d, filesDir=%{public}s",
               static_cast<int>(tracks_.size()), filesDir.c_str());
    return true;
}

void Engine::Shutdown() {
    TeardownCapturer(); // 锁外：内部自管理锁
    OH_AudioRenderer* ren = nullptr;
    {
        std::lock_guard<std::mutex> lk(engineMutex_);
        ren = renderer_;
        renderer_ = nullptr;
    }
    if (ren != nullptr) { // 锁外 release：RenderBlock 回调需 engineMutex_
        OH_AudioRenderer_Stop(ren);
        OH_AudioRenderer_Release(ren);
    }
    std::lock_guard<std::mutex> lk(engineMutex_);
    for (Track* t : tracks_) {
        delete t->fx;
        delete t;
    }
    tracks_.clear();
}

bool Engine::SetupRenderer() {
    OH_AudioStreamBuilder* builder = nullptr;
    OH_AudioStreamBuilder_Create(&builder, AUDIOSTREAM_TYPE_RENDERER);
    OH_AudioStreamBuilder_SetSamplingRate(builder, kSampleRate);
    OH_AudioStreamBuilder_SetChannelCount(builder, kChannels);
    OH_AudioStreamBuilder_SetSampleFormat(builder, AUDIOSTREAM_SAMPLE_F32LE);
    OH_AudioStreamBuilder_SetRendererInfo(builder, AUDIOSTREAM_USAGE_MUSIC);
    OH_AudioStreamBuilder_SetLatencyMode(builder, AUDIOSTREAM_LATENCY_MODE_FAST);
    OH_AudioStreamBuilder_SetFrameSizeInCallback(builder, kCallbackFrames);
    OH_AudioStreamBuilder_SetRendererWriteDataCallback(builder, OnRenderWrite, this);
    OH_AudioStreamBuilder_SetRendererInterruptCallback(builder, OnRenderInterrupt, this);
    OH_AudioStreamBuilder_SetRendererErrorCallback(builder, OnRenderError, this);
    OH_AudioStream_Result r = OH_AudioStreamBuilder_GenerateRenderer(builder, &renderer_);
    OH_AudioStreamBuilder_Destroy(builder);
    if (r != AUDIOSTREAM_SUCCESS || renderer_ == nullptr) {
        lastError_ = "generate renderer failed: " + std::to_string(static_cast<int>(r));
        return false;
    }
    return true;
}

bool Engine::SetupCapturer() {
    OH_AudioStreamBuilder* builder = nullptr;
    OH_AudioStreamBuilder_Create(&builder, AUDIOSTREAM_TYPE_CAPTURER);
    OH_AudioStreamBuilder_SetSamplingRate(builder, kSampleRate);
    OH_AudioStreamBuilder_SetChannelCount(builder, kChannels);
    OH_AudioStreamBuilder_SetSampleFormat(builder, AUDIOSTREAM_SAMPLE_F32LE);
    OH_AudioStreamBuilder_SetCapturerInfo(builder, AUDIOSTREAM_SOURCE_TYPE_MIC);
    OH_AudioStreamBuilder_SetLatencyMode(builder, AUDIOSTREAM_LATENCY_MODE_FAST);
    OH_AudioStreamBuilder_SetFrameSizeInCallback(builder, kCallbackFrames);
    OH_AudioStreamBuilder_SetCapturerReadDataCallback(builder, OnCapturerRead, this);
    OH_AudioStreamBuilder_SetCapturerErrorCallback(builder, OnCapturerError, this);
    OH_AudioStream_Result r = OH_AudioStreamBuilder_GenerateCapturer(builder, &capturer_);
    OH_AudioStreamBuilder_Destroy(builder);
    if (r != AUDIOSTREAM_SUCCESS || capturer_ == nullptr) {
        lastError_ = "generate capturer failed: " + std::to_string(static_cast<int>(r));
        return false;
    }
    return true;
}

void Engine::TeardownCapturer() {
    // 两阶段：持锁仅摘除（recId=-1 使回调在加锁前早退），锁外 stop/release。
    // Release 会 join 回调线程；采集回调只持 recMutex_（极短），持锁 join 才安全。
    OH_AudioCapturer* cap = nullptr;
    {
        std::lock_guard<std::mutex> lk(engineMutex_);
        recordingTrackId_.store(-1);
        cap = capturer_;
        capturer_ = nullptr;
    }
    if (cap != nullptr) {
        OH_AudioCapturer_Stop(cap);
        OH_AudioCapturer_Release(cap);
    }
    recTrack_.store(nullptr); // join 完成后再清指针，采集回调生命周期已结束
    captureInCb_.store(false);
    monitorFifo_.Clear();
    if (perfStartMs_.load() != 0) {
        PerfReport(); // 录音结束输出性能汇总（常驻调试）
        perfStartMs_.store(0);
    }
    if (growWorker_.joinable()) {
        growQuit_.store(true);
        growWorker_.join(); // 等在途扩容三段式完成（≤一次前缀拷贝时长）
        growQuit_.store(false);
    }
}

// ---------------- 走带控制 ----------------

bool Engine::StartRecording(int32_t trackId) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    lastError_.clear();
    if (state_.load() == TransportState::kRecording) {
        return true; // 已在录音
    }

    Track* target = nullptr;
    if (trackId >= 0) {
        target = FindTrackLocked(tracks_, trackId);
    }
    if (target == nullptr) {
        // 新建音轨
        target = new Track(nextTrackId_++, "", 0xFF3D6AFF);
        target->fx = new EffectChain();
        tracks_.push_back(target);
        ENGINE_LOG("StartRecording: new track id=%{public}d", target->Id());
    }

    // 清空并按当前播放头对齐（从播放头位置开始录，与前轨对齐叠加）
    int64_t head = static_cast<int64_t>(playheadFrames_.load());
    target->ClearAndPad(head);
    // 预留 60s 容量：起步阶段采集回调零扩容（配合 AppendInterleaved 大块增长，
    // 重分配停顿从"每 10ms 一次"降到分钟级一次，且只持 recMutex_ 不影响渲染）
    target->ReserveFrames(head + kSampleRate * 60);
    recordingTrackId_.store(target->Id());
    recTrack_.store(target); // 采集回调免锁查找（录音中 DeleteTrack 被拒绝，指针生命周期安全）
    monitorFifo_.Clear();

    if (capturer_ == nullptr) {
        if (!SetupCapturer()) {
            // 生成失败 capturer_ 为 null，无需 stop/release；不可持锁调 TeardownCapturer
            recordingTrackId_.store(-1);
            recTrack_.store(nullptr);
            monitorFifo_.Clear();
            ENGINE_LOG("StartRecording: %{public}s", lastError_.c_str());
            return false;
        }
    }
    OH_AudioCapturer_Start(capturer_);
    lastClickBeat_ = -1;
    state_.store(TransportState::kRecording);
    PerfStart(head);
    // 扩容 worker：本轮录音会话内待命，TeardownCapturer join
    growQuit_.store(false);
    if (!growWorker_.joinable()) {
        growWorker_ = std::thread([this] { GrowLoop(); });
    }
    ENGINE_LOG("StartRecording: track=%{public}d head=%{public}lld monitor=%{public}d",
               target->Id(), static_cast<long long>(head),
               monitorEnabled_.load() ? 1 : 0);
    return true;
}

void Engine::StopRecording() {
    bool wasRecording = false;
    {
        std::lock_guard<std::mutex> lk(engineMutex_);
        wasRecording = (state_.load() == TransportState::kRecording);
        if (!wasRecording) {
            return;
        }
        state_.store(TransportState::kPaused); // 录音提交后进入暂停，可短按继续播放
    }
    TeardownCapturer(); // 锁外 join 回调线程
    ENGINE_LOG("StopRecording: playhead=%{public}f", playheadFrames_.load() / kSampleRate);
}

void Engine::Play() {
    std::lock_guard<std::mutex> lk(engineMutex_);
    TransportState st = state_.load();
    if (st == TransportState::kRecording) {
        return; // 录音中不响应播放键（走带由录音键控制）
    }
    // 播完自动停止/暂停恰在末尾后再播：播放头归零从头播放。RenderBlock 到达主
    // 时长末尾会把播放头钉在 masterDur 并转 stopped，此后不回退则首块渲染即再次
    // 命中自动停条件，表现为"点播放没反应"。
    // （非录音态 recordingTrackId_ 已由 TeardownCapturer 归 -1，masterDur 含全部轨）
    const int64_t masterDur = MasterDurationFrames();
    if (masterDur > 0 && playheadFrames_.load() >= static_cast<double>(masterDur)) {
        playheadFrames_.store(0.0);
        ENGINE_LOG("Play: at end, rewind to 0");
    }
    lastClickBeat_ = -1;
    state_.store(TransportState::kPlaying);
    // 调试取证：点播放无响应类问题的排查锚点（head/masterDur/原状态一并提供）
    ENGINE_LOG("Play: state=%{public}d head=%{public}.2f masterDur=%{public}.2f",
               static_cast<int>(st), playheadFrames_.load() / kSampleRate,
               masterDur / static_cast<double>(kSampleRate));
}

void Engine::Pause() {
    bool wasRecording = false;
    {
        std::lock_guard<std::mutex> lk(engineMutex_);
        wasRecording = (state_.load() == TransportState::kRecording);
        state_.store(TransportState::kPaused);
    }
    if (wasRecording) {
        TeardownCapturer(); // 录音中暂停 = 结束录音并提交；锁外 join
    }
}

void Engine::Stop() {
    bool wasRecording = false;
    {
        std::lock_guard<std::mutex> lk(engineMutex_);
        wasRecording = (state_.load() == TransportState::kRecording);
        playheadFrames_.store(0.0);
        state_.store(TransportState::kStopped);
    }
    if (wasRecording) {
        TeardownCapturer(); // 锁外 join
    }
}

void Engine::Seek(double sec) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    if (state_.load() == TransportState::kRecording) {
        return; // 录音中不允许拖动
    }
    double s = sec < 0.0 ? 0.0 : sec;
    playheadFrames_.store(s * kSampleRate);
    lastClickBeat_ = -1;
}

int64_t Engine::MasterDurationFrames() {
    int64_t maxFrames = 0;
    const int32_t recId = recordingTrackId_.load();
    for (Track* t : tracks_) {
        if (recId == t->Id()) {
            continue;
        }
        maxFrames = std::max(maxFrames, t->Frames());
    }
    return maxFrames;
}

TransportInfo Engine::GetTransport() {
    std::lock_guard<std::mutex> lk(engineMutex_);
    TransportInfo info;
    info.state = state_.load();
    info.positionSec = playheadFrames_.load() / kSampleRate;
    double dur = MasterDurationFrames() / static_cast<double>(kSampleRate);
    if (state_.load() == TransportState::kRecording) {
        dur = std::max(dur, playheadFrames_.load() / kSampleRate);
    }
    info.durationSec = dur;
    info.recordingTrackId = recordingTrackId_.load();
    return info;
}

std::vector<TrackMeta> Engine::GetTracks() {
    std::lock_guard<std::mutex> lk(engineMutex_);
    // frames/durationSec 需与采集回调的追加互斥（追加只持 recMutex_，锁序 engine→rec）
    std::lock_guard<std::mutex> rlk(recMutex_);
    std::vector<TrackMeta> out;
    out.reserve(tracks_.size());
    for (Track* t : tracks_) {
        TrackMeta m;
        m.id = t->Id();
        m.name = t->Name();
        m.color = t->Color();
        m.mute = t->Mute();
        m.solo = t->Solo();
        m.playMode = t->PlayMode();
        m.frames = t->Frames();
        m.durationSec = t->DurationSec();
        m.fx = t->EffectSnapshot();
        out.push_back(m);
    }
    return out;
}

// ---------------- 音轨属性 ----------------

bool Engine::SetTrackName(int32_t id, const std::string& name) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    Track* t = FindTrackLocked(tracks_, id);
    if (t == nullptr) return false;
    t->SetName(name);
    return true;
}

bool Engine::SetTrackColor(int32_t id, uint32_t color) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    Track* t = FindTrackLocked(tracks_, id);
    if (t == nullptr) return false;
    t->SetColor(color);
    return true;
}

bool Engine::SetTrackMute(int32_t id, bool mute) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    Track* t = FindTrackLocked(tracks_, id);
    if (t == nullptr) return false;
    t->SetMute(mute);
    // Mute/Solo 互斥（docs/plan/实施中/音轨Mute-Solo互斥与选中延迟优化方案.md）：
    // 开 Mute 时清同轨 Solo；关 Mute 不动 Solo
    if (mute) {
        t->SetSolo(false);
    }
    return true;
}

bool Engine::SetTrackSolo(int32_t id, bool solo) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    Track* t = FindTrackLocked(tracks_, id);
    if (t == nullptr) return false;
    t->SetSolo(solo);
    // Mute/Solo 互斥：开 Solo 时清同轨 Mute；关 Solo 不动 Mute
    if (solo) {
        t->SetMute(false);
    }
    return true;
}

bool Engine::SetTrackLoop(int32_t id, bool loop) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    Track* t = FindTrackLocked(tracks_, id);
    if (t == nullptr) return false;
    t->SetPlayMode(loop ? TrackPlayMode::kLoop : TrackPlayMode::kPlayThrough);
    return true;
}

bool Engine::SetTrackEffect(int32_t id, int32_t effectType, bool enabled,
                            const EffectSettings* settingsAll) {
    std::lock_guard<std::mutex> lk(engineMutex_);
    Track* t = FindTrackLocked(tracks_, id);
    if (t == nullptr || effectType < 0 || effectType >= kEffectTypeCount) {
        return false;
    }
    EffectSettings s = t->EffectSnapshot();
    if (settingsAll != nullptr) {
        s = *settingsAll;
    }
    s.enabled[effectType] = enabled;
    t->SetEffectSettings(s);
    t->fx->ApplySettings(s);
    return true;
}

bool Engine::DeleteTrack(int32_t id) {
    {
        std::lock_guard<std::mutex> lk(engineMutex_);
        // 录音活动期拒绝删除：采集回调经 recTrack_ 直接持有该轨指针（追加时只持
        // recMutex_，不持本锁），录音未完全结束（含回调/扩容拷贝在途）时删除会
        // use-after-free
        if (recordingTrackId_.load() >= 0 || capturer_ != nullptr ||
            captureInCb_.load() || growBusy_.load()) {
            lastError_ = "录音过程中无法删除音轨";
            ENGINE_LOG("DeleteTrack: rejected id=%{public}d (recording)", id);
            return false;
        }
        for (auto it = tracks_.begin(); it != tracks_.end(); ++it) {
            if ((*it)->Id() == id) {
                delete (*it)->fx;
                delete *it;
                tracks_.erase(it);
                ENGINE_LOG("DeleteTrack: id=%{public}d remain=%{public}zu",
                           id, tracks_.size());
                return true;
            }
        }
    }
    lastError_ = "音轨不存在";
    return false;
}

void Engine::SetMonitorEnabled(bool enabled) {
    monitorEnabled_.store(enabled);
    ENGINE_LOG("SetMonitorEnabled: %{public}s", enabled ? "on" : "off");
}

void Engine::SetMetronome(bool enabled, double bpm) {
    metronomeOn_.store(enabled);
    bpm_.store(bpm < 40.0 ? 40.0 : (bpm > 300.0 ? 300.0 : bpm));
}

std::string Engine::GetLastError() {
    std::lock_guard<std::mutex> lk(engineMutex_);
    return lastError_;
}

// ---------------- 节拍器 ----------------

void Engine::MetronomeClick(int64_t frameAbs, float& l, float& r) {
    if (!metronomeOn_.load()) {
        return;
    }
    const double bpm = bpm_.load();
    const double beatFrames = kSampleRate * 60.0 / bpm;
    const int64_t beat = static_cast<int64_t>(std::floor(frameAbs / beatFrames));
    if (beat != lastClickBeat_) {
        lastClickBeat_ = beat;
        clickStartFrame_ = frameAbs;
        clickIsAccent_ = (beat % 4 == 0);
    }
    // 合成 40ms 指数衰减正弦
    const int64_t clickLen = static_cast<int64_t>(0.04f * kSampleRate);
    const int64_t dt = frameAbs - clickStartFrame_;
    if (dt >= 0 && dt < clickLen) {
        float t = static_cast<float>(dt) / kSampleRate;
        float freq = clickIsAccent_ ? 1000.0f : 600.0f;
        float env = std::exp(-t * 60.0f);
        float v = std::sin(2.0f * static_cast<float>(kPi) * freq * t) * env * 0.5f;
        l += v;
        r += v;
    }
}

// ---------------- 渲染 ----------------

void Engine::RenderBlock(float* interleaved, int32_t frames) {
    const TransportState st = state_.load();
    if (st == TransportState::kStopped || st == TransportState::kPaused) {
        std::memset(interleaved, 0, sizeof(float) * frames * kChannels);
        return;
    }

    // 性能自检：混音耗时峰值（录音期间由采集回调周期性汇总输出）
    const auto mixStart = std::chrono::steady_clock::now();

    // 控制操作均为短临界区；持久化经 ioBusy 旁路输出静音
    std::lock_guard<std::mutex> lk(engineMutex_);
    const int32_t recId = recordingTrackId_.load();
    const int64_t head = static_cast<int64_t>(playheadFrames_.load());

    // 播放至主时长末尾自动停止（录音时播放头持续前进，不触发）
    const int64_t masterDur = MasterDurationFrames();
    if (st == TransportState::kPlaying && masterDur > 0 && head + frames >= masterDur) {
        playheadFrames_.store(static_cast<double>(masterDur));
        state_.store(TransportState::kStopped);
        std::memset(interleaved, 0, sizeof(float) * frames * kChannels);
        UpdateMaxUs(perfMixMaxUs_, ElapsedUs(mixStart));
        ENGINE_LOG("Auto stop at end: playhead=%{public}lld",
                   static_cast<long long>(masterDur));
        return;
    }

    std::fill(mixL_.begin(), mixL_.end(), 0.0f);
    std::fill(mixR_.begin(), mixR_.end(), 0.0f);

    // Solo 优先
    bool anySolo = false;
    for (Track* t : tracks_) {
        if (recId == t->Id()) continue;
        if (t->Solo()) {
            anySolo = true;
            break;
        }
    }

    // 各轨回放：拷贝到单轨临时缓冲 → 效果链 → 累加主混音
    for (Track* t : tracks_) {
        if (recId == t->Id()) continue; // 录音轨走监听路径
        if (t->Mute()) continue;
        if (anySolo && !t->Solo()) continue;
        TrackPlayMode mode = t->PlayMode();
        float* tmpL = trackTmpL_.data();
        float* tmpR = trackTmpR_.data();
        std::fill(trackTmpL_.begin(), trackTmpL_.end(), 0.0f);
        std::fill(trackTmpR_.begin(), trackTmpR_.end(), 0.0f);
        t->MixInto(head, frames, mode, tmpL, tmpR);
        if (t->fx != nullptr) {
            t->fx->Process(tmpL, tmpR, frames);
        }
        for (int32_t i = 0; i < frames; ++i) {
            mixL_[i] += tmpL[i];
            mixR_[i] += tmpR[i];
        }
    }

    // 监听路径：录音轨实时信号 → 该轨效果链 → 混入主输出
    // monitorEnabled_ 默认关：内置麦克风+扬声器外放会产生回授啸叫，由设置页控制
    if (recId >= 0 && monitorEnabled_.load()) {
        int32_t got = monitorFifo_.Read(monitorBuf_.data(), frames);
        if (got == frames) {
            float* mL = monitorProcL_.data();
            float* mR = monitorProcR_.data();
            for (int32_t i = 0; i < frames; ++i) {
                mL[i] = monitorBuf_[i * 2];
                mR[i] = monitorBuf_[i * 2 + 1];
            }
            Track* rec = FindTrackLocked(tracks_, recId);
            if (rec != nullptr && rec->fx != nullptr) {
                rec->fx->Process(mL, mR, frames);
            }
            for (int32_t i = 0; i < frames; ++i) {
                mixL_[i] += mL[i];
                mixR_[i] += mR[i];
            }
        }
        // FIFO 欠载时本块不输出监听（等积攒），不阻塞
    }

    // 节拍器 + 主输出限幅
    for (int32_t i = 0; i < frames; ++i) {
        float l = mixL_[i];
        float r = mixR_[i];
        MetronomeClick(head + i, l, r);
        interleaved[i * 2] = std::clamp(l, -1.0f, 1.0f);
        interleaved[i * 2 + 1] = std::clamp(r, -1.0f, 1.0f);
    }

    // 推进播放头
    playheadFrames_.store(static_cast<double>(head + frames));
    UpdateMaxUs(perfMixMaxUs_, ElapsedUs(mixStart));
}

OH_AudioData_Callback_Result Engine::OnRenderWrite(OH_AudioRenderer* renderer,
                                                   void* userData, void* audioData,
                                                   int32_t audioDataSize) {
    Engine* self = static_cast<Engine*>(userData);
    int32_t frames = audioDataSize / (sizeof(float) * kChannels);
    if (self->ioBusy_.load()) {
        std::memset(audioData, 0, static_cast<size_t>(audioDataSize));
        return AUDIO_DATA_CALLBACK_RESULT_VALID;
    }
    self->RenderBlock(static_cast<float*>(audioData), frames);
    return AUDIO_DATA_CALLBACK_RESULT_VALID;
}

void Engine::OnCapturerRead(OH_AudioCapturer* capturer, void* userData,
                            void* audioData, int32_t audioDataSize) {
    Engine* self = static_cast<Engine*>(userData);
    int32_t frames = audioDataSize / (sizeof(float) * kChannels);
    const int32_t recId = self->recordingTrackId_.load();
    if (recId < 0) {
        return;
    }
    self->captureInCb_.store(true);
    float* data = static_cast<float*>(audioData);
    // 1) 写入录音轨缓冲。走 recTrack_ 缓存指针（StartRecording 设置、TeardownCapturer
    //    join 后清除，录音中 DeleteTrack 被拒绝 → 生命周期安全），追加只持 recMutex_：
    //    扩容 memmove 停顿绝不阻塞渲染回调（历史 bug：曾持 engineMutex_ 且每回调
    //    精确 reserve 重分配整段缓冲，导致播放头/计时持续落后墙钟）
    Track* t = self->recTrack_.load();
    if (t != nullptr) {
        const auto appendStart = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lk(self->recMutex_);
            t->AppendInterleaved(data, frames);
        }
        UpdateMaxUs(self->perfCapMaxUs_, ElapsedUs(appendStart));
    }
    // 2) 监听关闭时不推 FIFO（默认关，防外放回授啸叫）
    if (self->monitorEnabled_.load()) {
        self->monitorFifo_.Write(data, frames);
    }
    self->captureInCb_.store(false);
    // 3) 性能自检：每 300 次回调（约 3s）汇总一次
    const int64_t cb = self->perfCbCount_.fetch_add(1) + 1;
    if (cb % 300 == 0) {
        self->PerfReport();
    }
}

// ---------------- 录音性能自检 ----------------

void Engine::PerfStart(int64_t head) {
    perfStartHead_.store(head);
    perfStartMs_.store(SteadyMs());
    perfCbCount_.store(0);
    perfMixMaxUs_.store(0);
    perfCapMaxUs_.store(0);
    perfLastUnder_.store(0);
    perfLastOver_.store(0);
}

void Engine::PerfReport() {
    const double wallSec =
        static_cast<double>(SteadyMs() - perfStartMs_.load()) / 1000.0;
    const double headSec =
        (playheadFrames_.load() - static_cast<double>(perfStartHead_.load())) /
        kSampleRate;
    const double lagMs = (wallSec - headSec) * 1000.0;
    uint32_t under = 0;
    uint32_t over = 0;
    if (renderer_ != nullptr) {
        OH_AudioRenderer_GetUnderflowCount(renderer_, &under);
    }
    if (capturer_ != nullptr) {
        OH_AudioCapturer_GetOverflowCount(capturer_, &over);
    }
    const uint32_t dUnder = under - perfLastUnder_.exchange(under);
    const uint32_t dOver = over - perfLastOver_.exchange(over);
    char buf[192];
    std::snprintf(buf, sizeof(buf),
                  "perf: wall=%.2fs head=%.2fs lag=%.1fms underrun=+%u "
                  "overflow=+%u mixMax=%dus capMax=%dus fifo=%llu",
                  wallSec, headSec, lagMs, dUnder, dOver, perfMixMaxUs_.load(),
                  perfCapMaxUs_.load(),
                  static_cast<unsigned long long>(monitorFifo_.Depth()));
    ENGINE_LOG("%{public}s", buf);
}

// ---------------- 录音扩容 worker ----------------
// 真机实测：录音轨扩容 memmove 随时长线性变长（60s≈124ms / 300s≈387ms），若在
// 采集回调内执行会丢输入帧并连带阻塞渲染。改为后台线程三段式扩容：
//   Phase1（持 recMutex_，µs）：冻结前缀起点、保证余量
//   Phase2（无锁）：分配新缓冲 + 拷贝前缀（大块 memmove 在此，不碰音频线程）
//   Phase3（持 recMutex_，µs）：补拷尾部 + O(1) 交换
// 余量 <10s 触发，一次扩 +60s；AppendInterleaved 内保留锁内扩容兜底。

void Engine::GrowLoop() {
    while (!growQuit_.load()) {
        Track* t = recTrack_.load();
        if (t != nullptr && t->CapacityLeft(recMutex_) < kSampleRate * 10) {
            growBusy_.store(true);
            AsyncGrowOnce(t);
            growBusy_.store(false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void Engine::AsyncGrowOnce(Track* t) {
    const auto start = std::chrono::steady_clock::now();
    const int64_t n0 = t->GrowBegin(recMutex_, kSampleRate * 2);
    const size_t target =
        static_cast<size_t>(t->ChannelCapacity()) + static_cast<size_t>(kSampleRate) * 60;
    // reserve（mmap，无物理清零）+ resize(n0)（仅前缀区，随后被拷贝覆盖），
    // 避免 vector(target) 对整个 target 零初始化的 92MB 级 memset 挤占内存带宽、
    // 拖慢音频回调（真机实测 capMax 50ms / mixMax 20ms / lag +20ms 的成因）
    std::vector<float> nl, nr;
    nl.reserve(target);
    nr.reserve(target);
    nl.resize(static_cast<size_t>(n0));
    nr.resize(static_cast<size_t>(n0));
    t->GrowCopyPrefix(nl.data(), nr.data());
    const int64_t newCap = t->GrowCommit(recMutex_, std::move(nl), std::move(nr));
    ENGINE_LOG("AsyncGrow: prefix=%{public}lld newCap=%{public}lld ms=%{public}lld",
               static_cast<long long>(n0), static_cast<long long>(newCap),
               static_cast<long long>(ElapsedMs(start)));
}

void Engine::OnRenderInterrupt(OH_AudioRenderer* renderer, void* userData,
                               OH_AudioInterrupt_ForceType type,
                               OH_AudioInterrupt_Hint hint) {
    ENGINE_LOG("OnRenderInterrupt type=%{public}d hint=%{public}d",
               static_cast<int>(type), static_cast<int>(hint));
    Engine* self = static_cast<Engine*>(userData);
    // 被打断（如来电）时暂停走带
    if (hint == AUDIOSTREAM_INTERRUPT_HINT_PAUSE ||
        hint == AUDIOSTREAM_INTERRUPT_HINT_STOP) {
        self->Pause();
    }
}

void Engine::OnRenderError(OH_AudioRenderer* renderer, void* userData,
                           OH_AudioStream_Result error) {
    ENGINE_LOG("OnRenderError: %{public}d", static_cast<int>(error));
}

void Engine::OnCapturerError(OH_AudioCapturer* capturer, void* userData,
                             OH_AudioStream_Result error) {
    ENGINE_LOG("OnCapturerError: %{public}d", static_cast<int>(error));
}

// ---------------- 项目持久化 ----------------

bool Engine::SaveProject() {
    std::lock_guard<std::mutex> lk(engineMutex_);
    // PCM 序列化期间与采集回调追加互斥（锁序 engine→rec）。
    // 录音中退后台保存会短暂阻塞采集（与 v1 行为一致，v2 分块缓冲池根除）
    std::lock_guard<std::mutex> rlk(recMutex_);
    lastError_.clear();
    ioBusy_.store(true);
    const auto saveStart = std::chrono::steady_clock::now();
    bool ok = false;
    do {
        if (filesDir_.empty()) {
            lastError_ = "filesDir empty";
            break;
        }
        std::string dir = filesDir_ + "/daw_project";
        mkdir(dir.c_str(), 0755);
        std::string path = dir + "/project.dawproj";

        std::vector<uint8_t> out;
        // 按实际大小预留，避免 30MB+ 级向量增长反复拷贝（onBackground 主线程路径）
        size_t totalBytes = 12; // magic + version + sampleRate
        for (Track* t : tracks_) {
            totalBytes += 88 + t->Name().size() + static_cast<size_t>(t->Frames()) * 8;
        }
        out.reserve(totalBytes);
        AppendU32(out, kProjectMagic);
        AppendU32(out, kProjectVersion);
        AppendU32(out, kSampleRate);
        AppendU32(out, static_cast<uint32_t>(tracks_.size()));
        for (Track* t : tracks_) {
            AppendU32(out, static_cast<uint32_t>(t->Id()));
            AppendStr(out, t->Name());
            AppendU32(out, t->Color());
            EffectSettings s = t->EffectSnapshot();
            AppendU32(out, (t->Mute() ? 1u : 0u) | (t->Solo() ? 2u : 0u) |
                               (t->PlayMode() == TrackPlayMode::kLoop ? 4u : 0u));
            for (int i = 0; i < kEffectTypeCount; ++i) {
                AppendU32(out, s.enabled[i] ? 1u : 0u);
            }
            float params[kFxParamCount];
            PackFx(s, params);
            for (int i = 0; i < kFxParamCount; ++i) {
                AppendF32(out, params[i]);
            }
            int64_t n = t->Frames();
            AppendI64(out, n);
            for (int64_t i = 0; i < n; ++i) {
                AppendF32(out, t->Channel(i, 0));
                AppendF32(out, t->Channel(i, 1));
            }
        }

        FILE* f = fopen(path.c_str(), "wb");
        if (f == nullptr) {
            lastError_ = "open " + path + " failed";
            break;
        }
        size_t w = fwrite(out.data(), 1, out.size(), f);
        fclose(f);
        ok = (w == out.size());
        if (!ok) {
            lastError_ = "write incomplete";
        }
        ENGINE_LOG("SaveProject: %{public}s bytes=%{public}zu tracks=%{public}d ms=%{public}lld",
                   ok ? "ok" : "failed", out.size(), static_cast<int>(tracks_.size()),
                   ElapsedMs(saveStart));
    } while (false);
    ioBusy_.store(false);
    return ok;
}

bool Engine::LoadProject() {
    std::lock_guard<std::mutex> lk(engineMutex_);
    // 会 delete 全部音轨对象；录音/扩容拷贝在途时回收轨指针正被使用，必须拒绝
    if (recordingTrackId_.load() >= 0 || capturer_ != nullptr || growBusy_.load()) {
        lastError_ = "录音过程中无法加载项目";
        return false;
    }
    return LoadProjectLocked();
}

bool Engine::LoadProjectLocked() {
    lastError_.clear();
    ioBusy_.store(true);
    const auto loadStart = std::chrono::steady_clock::now();
    bool ok = false;
    do {
        if (filesDir_.empty()) {
            break; // 首次启动无项目属正常
        }
        std::string path = filesDir_ + "/daw_project/project.dawproj";
        FILE* f = fopen(path.c_str(), "rb");
        if (f == nullptr) {
            break; // 无历史项目
        }
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        std::vector<uint8_t> buf(static_cast<size_t>(size));
        size_t rd = fread(buf.data(), 1, buf.size(), f);
        fclose(f);
        if (rd != buf.size()) {
            break;
        }
        Reader r{buf};
        uint32_t magic = r.U32();
        if (!r.ok || magic != kProjectMagic) {
            lastError_ = "bad magic";
            break;
        }
        r.U32(); // version
        r.U32(); // sampleRate
        uint32_t trackCount = r.U32();
        for (Track* t : tracks_) {
            delete t->fx;
            delete t;
        }
        tracks_.clear();
        for (uint32_t i = 0; i < trackCount && r.ok; ++i) {
            uint32_t id = r.U32();
            std::string name = r.Str();
            uint32_t color = r.U32();
            uint32_t flags = r.U32();
            Track* t = new Track(static_cast<int32_t>(id), name, color);
            t->fx = new EffectChain();
            // 旧项目文件可能存有 Mute/Solo 同亮 flag；归一化为互斥，
            // 与可听性规则（Mute 优先）一致：保留 Mute、清 Solo
            bool mute = (flags & 1u) != 0;
            bool solo = (flags & 2u) != 0;
            if (mute && solo) {
                solo = false;
            }
            t->SetMute(mute);
            t->SetSolo(solo);
            t->SetPlayMode((flags & 4u) ? TrackPlayMode::kLoop : TrackPlayMode::kPlayThrough);
            EffectSettings s;
            for (int e = 0; e < kEffectTypeCount; ++e) {
                s.enabled[e] = r.U32() != 0;
            }
            float params[kFxParamCount];
            for (int p = 0; p < kFxParamCount; ++p) {
                params[p] = r.F32();
            }
            UnpackFx(params, s);
            t->SetEffectSettings(s);
            t->fx->ApplySettings(s);
            int64_t n = r.I64();
            // 分块读入 PCM：逐帧 364 万次 AppendInterleaved 会卡主线程超 10s
            // （见 docs/problems/待处理/启动加载大项目主线程冻结-LIFECYCLE_TIMEOUT.md）
            t->ReserveFrames(n);
            constexpr int64_t kLoadChunkFrames = 4800; // 100ms @48k
            std::vector<float> chunk(static_cast<size_t>(kLoadChunkFrames) * 2);
            for (int64_t got = 0; got < n && r.ok; got += kLoadChunkFrames) {
                const int64_t take = std::min(kLoadChunkFrames, n - got);
                for (int64_t j = 0; j < take; ++j) {
                    chunk[static_cast<size_t>(j) * 2] = r.F32();
                    chunk[static_cast<size_t>(j) * 2 + 1] = r.F32();
                }
                t->AppendInterleaved(chunk.data(), take);
            }
            tracks_.push_back(t);
            if (static_cast<int32_t>(id) >= nextTrackId_) {
                nextTrackId_ = static_cast<int32_t>(id) + 1;
            }
        }
        ok = r.ok;
        if (!ok) {
            lastError_ = "corrupt project file";
        }
        ENGINE_LOG("LoadProject: %{public}s tracks=%{public}d ms=%{public}lld",
                   ok ? "ok" : "failed", static_cast<int>(tracks_.size()),
                   ElapsedMs(loadStart));
    } while (false);
    ioBusy_.store(false);
    return ok;
}

} // namespace daw
