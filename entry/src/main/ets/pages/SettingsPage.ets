// SettingsPage.ets — 设置页：录音倒计时 / 颜色主题 / 当前连接设备
import { router } from '@kit.ArkUI';
import { audio } from '@kit.AudioKit';

import { AppSettings } from '../model/Settings';
import { THEMES } from '../model/Theme';

interface DeviceLabel {
  type: number;
  label: string;
}

function deviceTypeLabel(t: number): string {
  // DeviceType: MIC=15, USB_HEADSET=22, USB_DEVICE=25, FILE_SOURCE=28(内录) 等
  if (t === 15) {
    return '麦克风';
  } else if (t === 22 || t === 25 || t === 26) {
    return 'USB 设备';
  } else if (t === 28) {
    return '内录（回放采集）';
  } else if (t === 3 || t === 4) {
    return '有线耳机/麦克风';
  } else if (t === 7) {
    return '蓝牙麦克风';
  } else if (t === 2) {
    return '内置扬声器（无效输入）';
  }
  return `其他设备(type=${t})`;
}

@Entry
@Component
struct SettingsPage {
  @StorageProp('themeBg') themeBg: string = '#101014';
  @StorageProp('themeCard') themeCard: string = '#1C1C22';
  @StorageProp('themePrimary') themePrimary: string = '#3D6AFF';
  @StorageProp('themeText') themeText: string = '#F2F2F7';
  @StorageProp('themeSubText') themeSubText: string = '#8E8E93';
  @StorageProp('countdownSec') countdownSec: number = 3;
  @StorageProp('themeIndex') themeIndex: number = 0;
  @StorageProp('monitorEnabled') monitorEnabled: boolean = false;
  @State deviceInfo: string = '检测中…';

  aboutToAppear(): void {
    this.queryInputDevice();
  }

  queryInputDevice(): void {
    try {
      const mgr: audio.AudioRoutingManager =
        audio.getAudioManager().getRoutingManager();
      mgr.getDevices(audio.DeviceFlag.INPUT_DEVICES_FLAG).then((devices: audio.AudioDeviceDescriptors) => {
        if (devices.length === 0) {
          this.deviceInfo = '未检测到输入设备';
          return;
        }
        const labels: string[] = [];
        for (let i = 0; i < devices.length; i++) {
          const d: audio.AudioDeviceDescriptor = devices[i];
          labels.push(`${deviceTypeLabel(d.deviceType)}${d.name !== '' ? `(${d.name})` : ''}`);
        }
        this.deviceInfo = labels.join('、');
      }).catch((e: object) => {
        console.error(`getDevices failed: ${JSON.stringify(e)}`);
        this.deviceInfo = '设备查询失败';
      });
    } catch (e) {
      console.error(`queryInputDevice failed: ${JSON.stringify(e)}`);
      this.deviceInfo = '设备查询失败';
    }
  }

  @Builder
  sectionTitle(t: string) {
    Text(t)
      .fontSize(14).fontWeight(FontWeight.Medium)
      .fontColor(this.themeSubText)
      .margin({ top: 18, bottom: 8 })
      .width('100%')
  }

  build() {
    Column() {
      // 顶栏
      Row() {
        Row() {
          SymbolGlyph($r('sys.symbol.chevron_left'))
            .fontSize(26)
            .fontColor([this.themeText])
        }
        .width(44)
        .onClick(() => {
          router.back();
        })
        Text('设置')
          .fontSize(18).fontWeight(FontWeight.Bold)
          .fontColor(this.themeText)
          .layoutWeight(1)
        Blank().width(44)
      }
      .width('100%')
      .padding({ left: 12, right: 12, top: 8, bottom: 8 })

      Scroll() {
        Column() {
          this.sectionTitle('录音前倒计时（秒）')
          Row({ space: 16 }) {
            Button() {
              SymbolGlyph($r('sys.symbol.minus'))
                .fontSize(22)
                .fontColor([this.themeText])
            }
              .width(52).height(52)
              .backgroundColor(this.themeCard)
              .onClick(() => {
                AppSettings.setCountdown(this.countdownSec - 1);
              })
            Text(`${this.countdownSec}`)
              .fontSize(34).fontWeight(FontWeight.Bold)
              .fontColor(this.themePrimary)
              .width(70)
              .textAlign(TextAlign.Center)
            Button() {
              SymbolGlyph($r('sys.symbol.plus'))
                .fontSize(22)
                .fontColor([this.themeText])
            }
              .width(52).height(52)
              .backgroundColor(this.themeCard)
              .onClick(() => {
                AppSettings.setCountdown(this.countdownSec + 1);
              })
            Text('0 ~ 99，默认 3')
              .fontSize(12).fontColor(this.themeSubText)
          }
          .width('100%')

          this.sectionTitle('录音监听')
          Row() {
            Column() {
              Text('录音时实时监听麦克风信号')
                .fontSize(15).fontColor(this.themeText)
              Text('默认关闭。内置麦克风+扬声器外放监听会回授啸叫，开启后建议佩戴耳机。')
                .fontSize(12).fontColor(this.themeSubText)
                .margin({ top: 4 })
            }
            .alignItems(HorizontalAlign.Start)
            .layoutWeight(1)
            Toggle({ type: ToggleType.Switch, isOn: this.monitorEnabled })
              .selectedColor(this.themePrimary)
              .onChange((on: boolean) => {
                AppSettings.setMonitorEnabled(on);
              })
          }
          .width('100%')
          .padding(14)
          .borderRadius(12)
          .backgroundColor(this.themeCard)

          this.sectionTitle('颜色主题')
          Column({ space: 10 }) {
            ForEach(THEMES, (t: ThemeItem, i: number) => {
              Row() {
                Row()
                  .width(22).height(22).borderRadius(11)
                  .backgroundColor(t.primary)
                Text(t.name)
                  .fontSize(15).fontColor(this.themeText)
                  .margin({ left: 12 })
                  .layoutWeight(1)
                if (this.themeIndex === i) {
                  SymbolGlyph($r('sys.symbol.checkmark'))
                    .fontSize(16)
                    .fontColor([this.themePrimary])
                    .fontWeight(FontWeight.Bold)
                }
              }
              .width('100%')
              .padding(14)
              .borderRadius(12)
              .backgroundColor(this.themeCard)
              .border({
                width: this.themeIndex === i ? 2 : 0,
                color: this.themePrimary,
              })
              .onClick(() => {
                AppSettings.setTheme(i);
              })
            }, (t: ThemeItem) => t.name)
          }
          .width('100%')

          this.sectionTitle('当前连接设备（录音输入）')
          Row() {
            SymbolGlyph($r('sys.symbol.mic_fill'))
              .fontSize(20)
              .fontColor([this.themeText])
              .margin({ right: 10 })
            Text(this.deviceInfo)
              .fontSize(14).fontColor(this.themeText)
              .layoutWeight(1)
          }
          .width('100%')
          .padding(14)
          .borderRadius(12)
          .backgroundColor(this.themeCard)

          Text('提示：录音与监听建议佩戴耳机，避免外放声回授进麦克风。')
            .fontSize(12).fontColor(this.themeSubText)
            .margin({ top: 20 })
            .width('100%')
        }
        .padding({ left: 16, right: 16, bottom: 24 })
        .width('100%')
      }
      .layoutWeight(1)
      .scrollBar(BarState.Off)
    }
    .width('100%').height('100%')
    .backgroundColor(this.themeBg)
  }
}

// 与 Theme.ets 的 ThemeColors 保持一致（避免 ets 导入 interface 的限制）
interface ThemeItem {
  name: string;
  bg: string;
  card: string;
  primary: string;
  text: string;
  subText: string;
  record: string;
}
