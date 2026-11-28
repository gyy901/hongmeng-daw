// EntryAbility.ets — 应用入口：初始化 native 引擎、加载设置、退后台自动保存
import { AbilityConstant, UIAbility, Want } from '@kit.AbilityKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { window } from '@kit.ArkUI';
import { Context } from '@kit.AbilityKit';

import { daw } from '../utils/DawEngine';
import { AppSettings } from '../model/Settings';

const TAG: string = 'EntryAbility';

export default class EntryAbility extends UIAbility {
  onCreate(want: Want, launchParam: AbilityConstant.LaunchParam): void {
    hilog.info(0x3200, TAG, 'onCreate, filesDir=%{public}s', this.context.filesDir);
    const ok: boolean = daw.init(this.context.filesDir);
    hilog.info(0x3200, TAG, 'engine init %{public}s', ok ? 'ok' : 'failed');
    if (!ok) {
      console.error(`engine init failed: ${daw.getLastError()}`);
    }
    AppSettings.load(this.context);
  }

  onDestroy(): void {
    daw.saveProject();
    hilog.info(0x3200, TAG, 'onDestroy');
  }

  onWindowStageCreate(windowStage: window.WindowStage): void {
    windowStage.loadContent('pages/Index', (err) => {
      if (err.code) {
        hilog.error(0x3200, TAG, 'loadContent failed: %{public}s', JSON.stringify(err));
        return;
      }
      hilog.info(0x3200, TAG, 'loadContent ok');
    });
  }

  onWindowStageDestroy(): void {
    // 主窗口销毁，不做额外处理
  }

  onForeground(): void {
    // 回前台，无需处理
  }

  onBackground(): void {
    // 退后台自动保存项目（录音数据落盘）
    const ok: boolean = daw.saveProject();
    hilog.info(0x3200, TAG, 'onBackground saveProject %{public}s', ok ? 'ok' : 'failed');
  }
}
