// Types.ets — 与 native 引擎对齐的数据类型（跨页面共享）

export interface CompressorFx {
  thresholdDb: number; // -60 ~ 0
  ratio: number; // 1 ~ 20
  makeupDb: number; // 0 ~ 24
}

export interface DistortionFx {
  drive: number; // 0 ~ 1
  mix: number; // 0 ~ 1
}

export interface ChorusFx {
  rate: number; // Hz
  depth: number; // 0 ~ 1
  mix: number; // 0 ~ 1
}

export interface ReverbFx {
  room: number; // 0 ~ 1
  damp: number; // 0 ~ 1
  mix: number; // 0 ~ 1
}

export interface FxSettings {
  enabled: boolean[]; // [压缩, 失真, chorus, reverb]
  comp: CompressorFx;
  dist: DistortionFx;
  chorus: ChorusFx;
  reverb: ReverbFx;
}

export interface TrackInfo {
  id: number;
  name: string;
  color: number; // ARGB
  mute: boolean;
  solo: boolean;
  loop: boolean;
  durationSec: number;
  fx: FxSettings;
}

export interface TransportStateInfo {
  state: number; // 0停止 1播放 2录音 3暂停
  positionSec: number;
  durationSec: number;
  recordingTrackId: number;
}

// 走带状态常量
export const STATE_STOPPED: number = 0;
export const STATE_PLAYING: number = 1;
export const STATE_RECORDING: number = 2;
export const STATE_PAUSED: number = 3;

// 效果类型索引常量
export const FX_COMPRESSOR: number = 0;
export const FX_DISTORTION: number = 1;
export const FX_CHORUS: number = 2;
export const FX_REVERB: number = 3;

// 音轨颜色盘（ARGB）
export const TRACK_PALETTE: number[] = [
  0xFF3D6AFF, // 蓝
  0xFF34C759, // 绿
  0xFFFF9500, // 橙
  0xFFAF52FF, // 紫
  0xFFFF3B30, // 红
  0xFF00C7BE, // 青
  0xFFFFCC00, // 黄
  0xFFFF6482, // 粉
];

export function argbToString(argb: number): string {
  const v: number = argb >>> 0;
  let s: string = v.toString(16);
  while (s.length < 8) {
    s = '0' + s;
  }
  return '#' + s;
}

export function formatTime(sec: number): string {
  const s: number = Math.max(0, sec);
  const m: number = Math.floor(s / 60);
  const rest: number = s - m * 60;
  const whole: number = Math.floor(rest);
  const tenth: number = Math.floor((rest - whole) * 10);
  let mm: string = m.toString();
  if (mm.length < 2) {
    mm = '0' + mm;
  }
  let ss: string = whole.toString();
  if (ss.length < 2) {
    ss = '0' + ss;
  }
  return `${mm}:${ss}.${tenth}`;
}

export function defaultFxSettings(): FxSettings {
  const result: FxSettings = {
    enabled: [false, false, false, false],
    comp: { thresholdDb: -24, ratio: 4, makeupDb: 3 },
    dist: { drive: 0.3, mix: 1 },
    chorus: { rate: 0.6, depth: 0.5, mix: 0.35 },
    reverb: { room: 0.55, damp: 0.25, mix: 0.3 },
  };
  return result;
}
