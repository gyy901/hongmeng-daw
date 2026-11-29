// Settings.ets — 用户设置持久化（Preferences）
import { preferences } from '@kit.ArkData';
import { Context } from '@kit.AbilityKit';
import { applyTheme } from './Theme';
import { daw } from '../utils/DawEngine';

const STORE_NAME: string = 'daw_settings';

export class AppSettings {
  static store: preferences.Preferences | null = null;

  static async load(context: Context): Promise<void> {
    try {
      AppSettings.store = await preferences.getPreferences(context, STORE_NAME);
      const countdown: number =
        await AppSettings.store.get('countdownSec', 3) as number;
      const theme: number = await AppSettings.store.get('themeIndex', 0) as number;
      const bpm: number = await AppSettings.store.get('bpm', 120) as number;
      const monitor: boolean =
        await AppSettings.store.get('monitorEnabled', false) as boolean;
      AppStorage.setOrCreate('countdownSec', Math.max(0, Math.min(99, countdown)));
      AppStorage.setOrCreate('bpm', Math.max(40, Math.min(300, bpm)));
      // 录音监听默认关：外放+麦克风会回授啸叫，用户可在设置页开启
      AppStorage.setOrCreate('monitorEnabled', monitor);
      daw.setMonitorEnabled(monitor);
      applyTheme(theme);
    } catch (e) {
      console.error(`AppSettings.load failed: ${JSON.stringify(e)}`);
      daw.setMonitorEnabled(false);
      applyTheme(0);
    }
  }

  static async setCountdown(sec: number): Promise<void> {
    const v: number = Math.max(0, Math.min(99, Math.round(sec)));
    AppStorage.setOrCreate('countdownSec', v);
    if (AppSettings.store !== null) {
      await AppSettings.store.put('countdownSec', v);
      await AppSettings.store.flush();
    }
  }

  static async setTheme(index: number): Promise<void> {
    applyTheme(index);
    if (AppSettings.store !== null) {
      await AppSettings.store.put('themeIndex', index);
      await AppSettings.store.flush();
    }
  }

  static async setBpm(bpm: number): Promise<void> {
    const v: number = Math.max(40, Math.min(300, Math.round(bpm)));
    AppStorage.setOrCreate('bpm', v);
    if (AppSettings.store !== null) {
      await AppSettings.store.put('bpm', v);
      await AppSettings.store.flush();
    }
  }

  static async setMonitorEnabled(on: boolean): Promise<void> {
    AppStorage.setOrCreate('monitorEnabled', on);
    daw.setMonitorEnabled(on); // 录音中切换立即生效（下次回调起）
    if (AppSettings.store !== null) {
      await AppSettings.store.put('monitorEnabled', on);
      await AppSettings.store.flush();
    }
  }
}
