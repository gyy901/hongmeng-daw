// napi_init.cpp — NAPI 桥接：ArkTS ⇋ DawEngine
#include <cstring>
#include <string>

#include <hilog/log.h>

#include "napi/native_api.h"

#include "engine/daw_engine.h"
#include "engine/effects.h"
#include "types.h"

#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0x3200
#define LOG_TAG "DawNapi"
#define NAPI_LOG(...) OH_LOG_Print(LOG_APP, LOG_INFO, LOG_DOMAIN, LOG_TAG, __VA_ARGS__)

// 本 SDK 头文件未提供该便捷宏，此处自行定义
#ifndef DECLARE_NAPI_FUNCTION
#define DECLARE_NAPI_FUNCTION(name, func) \
    { (name), nullptr, (func), nullptr, nullptr, nullptr, napi_default, nullptr }
#endif

using daw::EffectSettings;
using daw::Engine;
using daw::kEffectTypeCount;
using daw::TrackMeta;

namespace {

// ---------- 工具 ----------
std::string GetStringArg(napi_env env, napi_callback_info info, size_t index) {
    size_t argc = 8;
    napi_value args[8];
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc <= index) {
        return "";
    }
    napi_valuetype type = napi_undefined;
    napi_typeof(env, args[index], &type);
    if (type != napi_string) {
        return "";
    }
    size_t len = 0;
    if (napi_get_value_string_utf8(env, args[index], nullptr, 0, &len) != napi_ok) {
        return "";
    }
    std::string out(len, '\0');
    if (len > 0) {
        napi_get_value_string_utf8(env, args[index], &out[0], len + 1, &len);
    }
    return out;
}

int32_t GetInt32Arg(napi_env env, napi_callback_info info, size_t index,
                    int32_t defVal = 0) {
    size_t argc = 8;
    napi_value args[8];
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc <= index) {
        return defVal;
    }
    napi_valuetype type = napi_undefined;
    napi_typeof(env, args[index], &type);
    if (type != napi_number) {
        return defVal;
    }
    int32_t v = defVal;
    if (napi_get_value_int32(env, args[index], &v) != napi_ok) {
        return defVal;
    }
    return v;
}

double GetDoubleArg(napi_env env, napi_callback_info info, size_t index,
                    double defVal = 0.0) {
    size_t argc = 8;
    napi_value args[8];
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc <= index) {
        return defVal;
    }
    napi_valuetype type = napi_undefined;
    napi_typeof(env, args[index], &type);
    if (type != napi_number) {
        return defVal;
    }
    double v = defVal;
    if (napi_get_value_double(env, args[index], &v) != napi_ok) {
        return defVal;
    }
    return v;
}

bool GetBoolArg(napi_env env, napi_callback_info info, size_t index,
                bool defVal = false) {
    size_t argc = 8;
    napi_value args[8];
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc <= index) {
        return defVal;
    }
    napi_valuetype type = napi_undefined;
    napi_typeof(env, args[index], &type);
    if (type != napi_boolean) {
        return defVal;
    }
    bool v = defVal;
    if (napi_get_value_bool(env, args[index], &v) != napi_ok) {
        return defVal;
    }
    return v;
}

napi_value MakeBool(napi_env env, bool v) {
    napi_value out;
    napi_get_boolean(env, v, &out);
    return out;
}

napi_value MakeInt32(napi_env env, int32_t v) {
    napi_value out;
    napi_create_int32(env, v, &out);
    return out;
}

napi_value MakeDouble(napi_env env, double v) {
    napi_value out;
    napi_create_double(env, v, &out);
    return out;
}

napi_value MakeString(napi_env env, const std::string& s) {
    napi_value out;
    napi_create_string_utf8(env, s.c_str(), s.size(), &out);
    return out;
}

// 从 JS 对象读取 double 字段（缺省返回默认值）
double GetObjDouble(napi_env env, napi_value obj, const char* key, double defVal) {
    napi_value v;
    bool has = false;
    if (napi_get_named_property(env, obj, key, &v) != napi_ok) return defVal;
    if (napi_has_named_property(env, obj, key, &has) != napi_ok || !has) return defVal;
    double d = defVal;
    if (napi_get_value_double(env, v, &d) != napi_ok) return defVal;
    return d;
}

// ---------- 解析效果设置对象 ----------
// 结构：{enabled:[b0..b3], comp:{thresholdDb,ratio,makeupDb}, dist:{drive,mix},
//        chorus:{rate,depth,mix}, reverb:{room,damp,mix}}
bool ParseFxSettings(napi_env env, napi_value obj, EffectSettings& out) {
    napi_value arr;
    if (napi_get_named_property(env, obj, "enabled", &arr) != napi_ok) {
        return false;
    }
    uint32_t len = 0;
    napi_get_array_length(env, arr, &len);
    for (uint32_t i = 0; i < len && i < static_cast<uint32_t>(kEffectTypeCount); ++i) {
        napi_value e;
        bool b = false;
        if (napi_get_element(env, arr, i, &e) == napi_ok &&
            napi_get_value_bool(env, e, &b) == napi_ok) {
            out.enabled[i] = b;
        }
    }
    napi_value sub;
    if (napi_get_named_property(env, obj, "comp", &sub) == napi_ok) {
        out.comp.thresholdDb = static_cast<float>(GetObjDouble(env, sub, "thresholdDb", out.comp.thresholdDb));
        out.comp.ratio = static_cast<float>(GetObjDouble(env, sub, "ratio", out.comp.ratio));
        out.comp.makeupDb = static_cast<float>(GetObjDouble(env, sub, "makeupDb", out.comp.makeupDb));
    }
    if (napi_get_named_property(env, obj, "dist", &sub) == napi_ok) {
        out.dist.drive = static_cast<float>(GetObjDouble(env, sub, "drive", out.dist.drive));
        out.dist.mix = static_cast<float>(GetObjDouble(env, sub, "mix", out.dist.mix));
    }
    if (napi_get_named_property(env, obj, "chorus", &sub) == napi_ok) {
        out.chorus.rate = static_cast<float>(GetObjDouble(env, sub, "rate", out.chorus.rate));
        out.chorus.depth = static_cast<float>(GetObjDouble(env, sub, "depth", out.chorus.depth));
        out.chorus.mix = static_cast<float>(GetObjDouble(env, sub, "mix", out.chorus.mix));
    }
    if (napi_get_named_property(env, obj, "reverb", &sub) == napi_ok) {
        out.reverb.room = static_cast<float>(GetObjDouble(env, sub, "room", out.reverb.room));
        out.reverb.damp = static_cast<float>(GetObjDouble(env, sub, "damp", out.reverb.damp));
        out.reverb.mix = static_cast<float>(GetObjDouble(env, sub, "mix", out.reverb.mix));
    }
    return true;
}

// ---------- 导出函数 ----------

napi_value JsInit(napi_env env, napi_callback_info info) {
    std::string filesDir = GetStringArg(env, info, 0);
    bool ok = Engine::Instance().Init(filesDir);
    return MakeBool(env, ok);
}

napi_value JsStartRecording(napi_env env, napi_callback_info info) {
    int32_t trackId = GetInt32Arg(env, info, 0, -1);
    bool ok = Engine::Instance().StartRecording(trackId);
    return MakeBool(env, ok);
}

napi_value JsStopRecording(napi_env env, napi_callback_info info) {
    Engine::Instance().StopRecording();
    return nullptr;
}

napi_value JsPlay(napi_env env, napi_callback_info info) {
    Engine::Instance().Play();
    return nullptr;
}

napi_value JsPause(napi_env env, napi_callback_info info) {
    Engine::Instance().Pause();
    return nullptr;
}

napi_value JsStop(napi_env env, napi_callback_info info) {
    Engine::Instance().Stop();
    return nullptr;
}

napi_value JsSeek(napi_env env, napi_callback_info info) {
    Engine::Instance().Seek(GetDoubleArg(env, info, 0, 0.0));
    return nullptr;
}

napi_value JsGetState(napi_env env, napi_callback_info info) {
    daw::TransportInfo t = Engine::Instance().GetTransport();
    napi_value out;
    napi_create_object(env, &out);
    napi_value v;
    napi_create_int32(env, static_cast<int32_t>(t.state), &v);
    napi_set_named_property(env, out, "state", v);
    napi_create_double(env, t.positionSec, &v);
    napi_set_named_property(env, out, "positionSec", v);
    napi_create_double(env, t.durationSec, &v);
    napi_set_named_property(env, out, "durationSec", v);
    napi_create_int32(env, t.recordingTrackId, &v);
    napi_set_named_property(env, out, "recordingTrackId", v);
    return out;
}

// 调试：音轨数量变化时，对即将交给 ArkTS 的数组做一次读回自检
// （与 DawEngine 同 domain；过滤：hilog | grep -E "DawEngine|DawNapi|DawUI"）
void LogTracksSelfCheck(napi_env env, size_t nativeCount, napi_value arr) {
    static size_t lastCount = static_cast<size_t>(-1);
    if (nativeCount == lastCount) {
        return;
    }
    lastCount = nativeCount;
    uint32_t len = 0;
    const napi_status stLen = napi_get_array_length(env, arr, &len);
    bool isArray = false;
    napi_is_array(env, arr, &isArray);
    int32_t firstId = -1;
    napi_valuetype firstType = napi_undefined;
    if (nativeCount > 0) {
        napi_value first = nullptr;
        if (napi_get_element(env, arr, 0, &first) == napi_ok) {
            napi_typeof(env, first, &firstType);
            napi_value idVal = nullptr;
            if (napi_get_named_property(env, first, "id", &idVal) == napi_ok) {
                napi_get_value_int32(env, idVal, &firstId);
            }
        }
    }
    NAPI_LOG("JsGetTracks self-check: native=%{public}zu readback_len=%{public}u "
             "(status=%{public}d) is_array=%{public}d first_type=%{public}d first_id=%{public}d",
             nativeCount, len, static_cast<int>(stLen), isArray ? 1 : 0,
             static_cast<int>(firstType), firstId);
}

napi_value JsGetTracks(napi_env env, napi_callback_info info) {
    std::vector<TrackMeta> tracks = Engine::Instance().GetTracks();
    napi_value arr = nullptr;
    if (napi_create_array_with_length(env, tracks.size(), &arr) != napi_ok || arr == nullptr) {
        NAPI_LOG("JsGetTracks: create_array failed n=%{public}zu", tracks.size());
        napi_value empty = nullptr;
        napi_create_array(env, &empty);
        return empty;
    }
    for (size_t i = 0; i < tracks.size(); ++i) {
        const TrackMeta& m = tracks[i];
        napi_value obj;
        napi_create_object(env, &obj);
        napi_value v;
        napi_create_int32(env, m.id, &v);
        napi_set_named_property(env, obj, "id", v);
        napi_create_string_utf8(env, m.name.c_str(), m.name.size(), &v);
        napi_set_named_property(env, obj, "name", v);
        napi_create_int64(env, m.color, &v);
        napi_set_named_property(env, obj, "color", v);
        napi_get_boolean(env, m.mute, &v);
        napi_set_named_property(env, obj, "mute", v);
        napi_get_boolean(env, m.solo, &v);
        napi_set_named_property(env, obj, "solo", v);
        napi_get_boolean(env, m.playMode == daw::TrackPlayMode::kLoop, &v);
        napi_set_named_property(env, obj, "loop", v);
        napi_create_double(env, m.durationSec, &v);
        napi_set_named_property(env, obj, "durationSec", v);

        // 效果设置对象
        napi_value fx;
        napi_create_object(env, &fx);
        napi_value enabledArr;
        napi_create_array_with_length(env, kEffectTypeCount, &enabledArr);
        for (int e = 0; e < kEffectTypeCount; ++e) {
            napi_value b;
            napi_get_boolean(env, m.fx.enabled[e], &b);
            napi_set_element(env, enabledArr, e, b);
        }
        napi_set_named_property(env, fx, "enabled", enabledArr);
        napi_value sub;
        napi_create_object(env, &sub);
        napi_create_double(env, m.fx.comp.thresholdDb, &v);
        napi_set_named_property(env, sub, "thresholdDb", v);
        napi_create_double(env, m.fx.comp.ratio, &v);
        napi_set_named_property(env, sub, "ratio", v);
        napi_create_double(env, m.fx.comp.makeupDb, &v);
        napi_set_named_property(env, sub, "makeupDb", v);
        napi_set_named_property(env, fx, "comp", sub);
        napi_create_object(env, &sub);
        napi_create_double(env, m.fx.dist.drive, &v);
        napi_set_named_property(env, sub, "drive", v);
        napi_create_double(env, m.fx.dist.mix, &v);
        napi_set_named_property(env, sub, "mix", v);
        napi_set_named_property(env, fx, "dist", sub);
        napi_create_object(env, &sub);
        napi_create_double(env, m.fx.chorus.rate, &v);
        napi_set_named_property(env, sub, "rate", v);
        napi_create_double(env, m.fx.chorus.depth, &v);
        napi_set_named_property(env, sub, "depth", v);
        napi_create_double(env, m.fx.chorus.mix, &v);
        napi_set_named_property(env, sub, "mix", v);
        napi_set_named_property(env, fx, "chorus", sub);
        napi_create_object(env, &sub);
        napi_create_double(env, m.fx.reverb.room, &v);
        napi_set_named_property(env, sub, "room", v);
        napi_create_double(env, m.fx.reverb.damp, &v);
        napi_set_named_property(env, sub, "damp", v);
        napi_create_double(env, m.fx.reverb.mix, &v);
        napi_set_named_property(env, sub, "mix", v);
        napi_set_named_property(env, fx, "reverb", sub);
        napi_set_named_property(env, obj, "fx", fx);

        if (napi_set_element(env, arr, static_cast<uint32_t>(i), obj) != napi_ok) {
            NAPI_LOG("JsGetTracks: set_element failed i=%{public}zu", i);
        }
    }
    LogTracksSelfCheck(env, tracks.size(), arr);
    return arr;
}

napi_value JsSetTrackName(napi_env env, napi_callback_info info) {
    int32_t id = GetInt32Arg(env, info, 0, -1);
    std::string name = GetStringArg(env, info, 1);
    return MakeBool(env, Engine::Instance().SetTrackName(id, name));
}

napi_value JsSetTrackColor(napi_env env, napi_callback_info info) {
    int32_t id = GetInt32Arg(env, info, 0, -1);
    uint32_t color = static_cast<uint32_t>(GetInt32Arg(env, info, 1, -1));
    return MakeBool(env, Engine::Instance().SetTrackColor(id, color));
}

napi_value JsSetTrackMute(napi_env env, napi_callback_info info) {
    int32_t id = GetInt32Arg(env, info, 0, -1);
    return MakeBool(env, Engine::Instance().SetTrackMute(id, GetBoolArg(env, info, 1)));
}

napi_value JsSetTrackSolo(napi_env env, napi_callback_info info) {
    int32_t id = GetInt32Arg(env, info, 0, -1);
    return MakeBool(env, Engine::Instance().SetTrackSolo(id, GetBoolArg(env, info, 1)));
}

napi_value JsSetTrackLoop(napi_env env, napi_callback_info info) {
    int32_t id = GetInt32Arg(env, info, 0, -1);
    return MakeBool(env, Engine::Instance().SetTrackLoop(id, GetBoolArg(env, info, 1)));
}

napi_value JsSetEffect(napi_env env, napi_callback_info info) {
    int32_t id = GetInt32Arg(env, info, 0, -1);
    int32_t type = GetInt32Arg(env, info, 1, -1);
    bool enabled = GetBoolArg(env, info, 2);
    // 第 4 参可选：完整效果设置对象
    size_t argc = 8;
    napi_value args[8];
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    EffectSettings settings;
    const EffectSettings* ptr = nullptr;
    if (argc > 3) {
        napi_valuetype vt = napi_undefined;
        napi_typeof(env, args[3], &vt);
        if (vt == napi_object && ParseFxSettings(env, args[3], settings)) {
            ptr = &settings;
        }
    }
    return MakeBool(env, Engine::Instance().SetTrackEffect(id, type, enabled, ptr));
}

napi_value JsSetMetronome(napi_env env, napi_callback_info info) {
    bool enabled = GetBoolArg(env, info, 0);
    double bpm = GetDoubleArg(env, info, 1, 120.0);
    Engine::Instance().SetMetronome(enabled, bpm);
    return nullptr;
}

napi_value JsSetMonitorEnabled(napi_env env, napi_callback_info info) {
    Engine::Instance().SetMonitorEnabled(GetBoolArg(env, info, 0));
    return nullptr;
}

napi_value JsGetMonitorEnabled(napi_env env, napi_callback_info info) {
    return MakeBool(env, Engine::Instance().MonitorEnabled());
}

napi_value JsDeleteTrack(napi_env env, napi_callback_info info) {
    int32_t id = GetInt32Arg(env, info, 0, -1);
    return MakeBool(env, Engine::Instance().DeleteTrack(id));
}

napi_value JsSaveProject(napi_env env, napi_callback_info info) {
    return MakeBool(env, Engine::Instance().SaveProject());
}

napi_value JsLoadProject(napi_env env, napi_callback_info info) {
    return MakeBool(env, Engine::Instance().LoadProject());
}

napi_value JsGetLastError(napi_env env, napi_callback_info info) {
    return MakeString(env, Engine::Instance().GetLastError());
}

// ---------- 模块注册 ----------
napi_property_descriptor g_props[] = {
    DECLARE_NAPI_FUNCTION("init", JsInit),
    DECLARE_NAPI_FUNCTION("startRecording", JsStartRecording),
    DECLARE_NAPI_FUNCTION("stopRecording", JsStopRecording),
    DECLARE_NAPI_FUNCTION("play", JsPlay),
    DECLARE_NAPI_FUNCTION("pause", JsPause),
    DECLARE_NAPI_FUNCTION("stop", JsStop),
    DECLARE_NAPI_FUNCTION("seek", JsSeek),
    DECLARE_NAPI_FUNCTION("getState", JsGetState),
    DECLARE_NAPI_FUNCTION("getTracks", JsGetTracks),
    DECLARE_NAPI_FUNCTION("setTrackName", JsSetTrackName),
    DECLARE_NAPI_FUNCTION("setTrackColor", JsSetTrackColor),
    DECLARE_NAPI_FUNCTION("setTrackMute", JsSetTrackMute),
    DECLARE_NAPI_FUNCTION("setTrackSolo", JsSetTrackSolo),
    DECLARE_NAPI_FUNCTION("setTrackLoop", JsSetTrackLoop),
    DECLARE_NAPI_FUNCTION("setEffect", JsSetEffect),
    DECLARE_NAPI_FUNCTION("setMetronome", JsSetMetronome),
    DECLARE_NAPI_FUNCTION("setMonitorEnabled", JsSetMonitorEnabled),
    DECLARE_NAPI_FUNCTION("getMonitorEnabled", JsGetMonitorEnabled),
    DECLARE_NAPI_FUNCTION("deleteTrack", JsDeleteTrack),
    DECLARE_NAPI_FUNCTION("saveProject", JsSaveProject),
    DECLARE_NAPI_FUNCTION("loadProject", JsLoadProject),
    DECLARE_NAPI_FUNCTION("getLastError", JsGetLastError),
};

EXTERN_C_START
napi_value DawEngineRegister(napi_env env, napi_value exports) {
    napi_define_properties(
        env, exports,
        sizeof(g_props) / sizeof(g_props[0]), g_props);
    return exports;
}
EXTERN_C_END

napi_module g_dawModule = {
    .nm_version = 1,
    .nm_flags = 0,
    .nm_filename = nullptr,
    .nm_register_func = DawEngineRegister,
    .nm_modname = "daw_engine",
    .nm_priv = nullptr,
    .reserved = {0},
};

} // namespace

extern "C" __attribute__((constructor)) void RegisterDawEngineModule(void) {
    napi_module_register(&g_dawModule);
}
