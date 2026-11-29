// BpmDialog.ets — 节拍器 BPM 调整弹窗（走带区节拍器按钮长按触发）
import { AppSettings } from '../model/Settings';
import { daw } from '../utils/DawEngine';

@CustomDialog
export struct BpmDialog {
  controller: CustomDialogController;
  onDone: () => void = () => {};

  @StorageProp('themeCard') themeCard: string = '#1C1C22';
  @StorageProp('themeText') themeText: string = '#F2F2F7';
  @StorageProp('themeSubText') themeSubText: string = '#8E8E93';
  @StorageProp('themePrimary') themePrimary: string = '#3D6AFF';
  @StorageLink('bpm') bpmValue: number = 120;

  build() {
    Column() {
      Text('节拍器 BPM')
        .fontSize(18).fontWeight(FontWeight.Bold)
        .fontColor(this.themeText)
        .margin({ bottom: 8 })

      Row({ space: 16 }) {
        Button() {
          SymbolGlyph($r('sys.symbol.minus'))
            .fontSize(20)
            .fontColor([this.themeText])
        }
          .width(48).height(48)
          .backgroundColor(this.themeCard)
          .onClick(() => {
            this.bpmValue = Math.max(40, this.bpmValue - 1);
          })
        Text(`${this.bpmValue}`)
          .fontSize(36).fontWeight(FontWeight.Bold)
          .fontColor(this.themePrimary)
          .width(90)
          .textAlign(TextAlign.Center)
        Button() {
          SymbolGlyph($r('sys.symbol.plus'))
            .fontSize(20)
            .fontColor([this.themeText])
        }
          .width(48).height(48)
          .backgroundColor(this.themeCard)
          .onClick(() => {
            this.bpmValue = Math.min(300, this.bpmValue + 1);
          })
      }
      .margin({ top: 6, bottom: 6 })

      Slider({
        value: this.bpmValue,
        min: 40,
        max: 300,
        step: 1,
      })
        .selectedColor(this.themePrimary)
        .trackColor(this.themeSubText)
        .width('100%')
        .onChange((value: number, mode: SliderChangeMode) => {
          if (mode === SliderChangeMode.End || mode === SliderChangeMode.Click) {
            this.bpmValue = Math.round(value);
          }
        })

      Row({ space: 12 }) {
        Button('快选 80')
          .backgroundColor(this.themeCard).fontColor(this.themeText)
          .onClick(() => {
            this.bpmValue = 80;
          })
        Button('快选 120')
          .backgroundColor(this.themeCard).fontColor(this.themeText)
          .onClick(() => {
            this.bpmValue = 120;
          })
      }.margin({ top: 10 })

      Button('完成')
        .width('100%')
        .backgroundColor(this.themePrimary)
        .fontColor('#FFFFFF')
        .margin({ top: 14 })
        .onClick(() => {
          AppSettings.setBpm(this.bpmValue);
          daw.setMetronome(AppStorage.get<boolean>('metronomeOn') === true, this.bpmValue);
          this.onDone();
          this.controller.close();
        })
    }
    .padding(18)
    .backgroundColor(this.themeCard)
    .borderRadius(16)
    .width('88%')
  }
}
