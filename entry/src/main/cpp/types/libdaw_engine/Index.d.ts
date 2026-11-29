/**
 * libdaw_engine.so NAPI 类型声明
 */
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

export const init: (filesDir: string) => boolean;
export const startRecording: (trackId: number) => boolean;
export const stopRecording: () => void;
export const play: () => void;
export const pause: () => void;
export const stop: () => void;
export const seek: (seconds: number) => void;
export const getState: () => TransportStateInfo;
export const getTracks: () => TrackInfo[];
export const setTrackName: (trackId: number, name: string) => boolean;
export const setTrackColor: (trackId: number, color: number) => boolean;
export const setTrackMute: (trackId: number, mute: boolean) => boolean;
export const setTrackSolo: (trackId: number, solo: boolean) => boolean;
export const setTrackLoop: (trackId: number, loop: boolean) => boolean;
export const setEffect: (trackId: number, effectType: number, enabled: boolean, settings?: FxSettings) => boolean;
export const setMetronome: (enabled: boolean, bpm: number) => void;
export const setMonitorEnabled: (enabled: boolean) => void;
export const getMonitorEnabled: () => boolean;
export const deleteTrack: (trackId: number) => boolean;
export const saveProject: () => boolean;
export const loadProject: () => boolean;
export const getLastError: () => string;
