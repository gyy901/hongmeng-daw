// Index.ets — 主页面：音轨区（组/手势）+ 走带 + 播放条 + 倒计时
import { router } from '@kit.ArkUI';
import { abilityAccessCtrl, common, Permissions } from '@kit.AbilityKit';
import { promptAction } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';

import { daw } from '../utils/DawEngine';
import {
  STATE_STOPPED, STATE_PLAYING, STATE_RECORDING, STATE_PAUSED,
  FX_COMPRESSOR, FX_DISTORTION, FX_CHORUS, FX_REVERB,
  TRACK_PALETTE, argbToString, formatTime, defaultFxSettings,
} from '../model/Types';
import { TrackInfo, TransportStateInfo, FxSettings } from 'libdaw_engine.so';
import { AppSettings } from '../model/Settings';
import { BpmDialog } from './BpmDialog';

const MIC_PERMISSIONS: Permissions[] = ['ohos.permission.MICROPHONE'];

// 调试日志：与原生引擎同 domain，一并过滤：hilog | grep -E "DawEngine|DawNapi|DawUI"
const LOG_DOMAIN: number = 0x3200;
const LOG_TAG: string = 'DawUI';

// 音轨槽位：TrackInfo 或 null（空位）
type TrackSlot = TrackInfo | null;

@CustomDialog
struct TrackEditDialog {
  controller: CustomDialogController;
  @Link editTrackId: number;
  @Link editName: string;
  @Link editColor: number;
  @Link editFx: FxSettings;
  onSaved: () => void = () => {};
  onDeleted: () => void = () => {};

  @StorageProp('themeCard') themeCard: string = '#1C1C22';
  @StorageProp('themeText') themeText: string = '#F2F2F7';
  @StorageProp('themeSubText') themeSubText: string = '#8E8E93';
  @StorageProp('themePrimary') themePrimary: string = '#3D6AFF';

  // 以“整体重建”方式更新 editFx，保证弹窗内响应式刷新
  copyFxWith(mutator: (s: FxSettings) => void): void {
    const copied: FxSettings = {
      enabled: this.editFx.enabled.slice(),
      comp: {
        thresholdDb: this.editFx.comp.thresholdDb,
        ratio: this.editFx.comp.ratio,
        makeupDb: this.editFx.comp.makeupDb,
      },
      dist: {
        drive: this.editFx.dist.drive,
        mix: this.editFx.dist.mix,
      },
      chorus: {
        rate: this.editFx.chorus.rate,
        depth: this.editFx.chorus.depth,
        mix: this.editFx.chorus.mix,
      },
      reverb: {
        room: this.editFx.reverb.room,
        damp: this.editFx.reverb.damp,
        mix: this.editFx.reverb.mix,
      },
    };
    mutator(copied);
    this.editFx = copied;
  }

  fmtParam(v: number): string {
    if (Math.abs(v) >= 10) {
      return v.toFixed(0);
    }
    return v.toFixed(2);
  }

  @Builder
  fxRow(title: string, index: number, paramTitles: string[],
        getVal: (i: number) => number,
        paramMin: number[], paramMax: number[],
        onParam: (i: number, v: number) => void) {
    Column() {
      Row() {
        Text(title).fontSize(15).fontColor(this.themeText).layoutWeight(1)
        Toggle({ type: ToggleType.Switch, isOn: this.editFx.enabled[index] })
          .selectedColor(this.themePrimary)
          .onChange((on: boolean) => {
            this.copyFxWith((s: FxSettings) => {
              s.enabled[index] = on;
            });
          })
      }.width('100%')

      if (this.editFx.enabled[index]) {
        ForEach(paramTitles, (pt: string, i: number) => {
          Row() {
            Text(pt).fontSize(12).fontColor(this.themeSubText).width(72)
            Slider({
              value: getVal(i),
              min: paramMin[i],
              max: paramMax[i],
              step: (paramMax[i] - paramMin[i]) / 100,
            })
              .selectedColor(this.themePrimary)
              .trackColor(this.themeSubText)
              .layoutWeight(1)
              .onChange((v: number, mode: SliderChangeMode) => {
                onParam(i, v);
              })
            Text(this.fmtParam(getVal(i))).fontSize(12)
              .fontColor(this.themeSubText).width(44).textAlign(TextAlign.End)
          }.width('100%').margin({ top: 4 })
        }, (pt: string) => pt)
      }
    }
    .width('100%')
    .padding({ top: 10, bottom: 10 })
  }

  saveAll(): void {
    daw.setTrackName(this.editTrackId, this.editName);
    daw.setTrackColor(this.editTrackId, this.editColor);
    for (let i = 0; i < 4; i++) {
      daw.setEffect(this.editTrackId, i, this.editFx.enabled[i], this.editFx);
    }
    this.onSaved();
    this.controller.close();
  }

  // 删除音轨：二次确认后调引擎；录音中引擎会拒绝（toast 引擎错误信息）
  confirmDelete(): void {
    AlertDialog.show({
      message: `确定删除"${this.editName === '' ? `音轨 ${this.editTrackId + 1}` : this.editName}"？删除后不可恢复。`,
      autoCancel: true,
      alignment: DialogAlignment.Center,
      primaryButton: {
        value: '取消',
        action: () => {},
      },
      secondaryButton: {
        value: '删除',
        fontColor: '#FF4D4F',
        action: () => {
          this.doDelete();
        },
      },
    });
  }

  doDelete(): void {
    const ok: boolean = daw.deleteTrack(this.editTrackId);
    if (ok) {
      this.controller.close();
      this.onDeleted();
    } else {
      promptAction.showToast({ message: `无法删除：${daw.getLastError()}` });
    }
  }

  build() {
    Scroll() {
      Column() {
        Text('音轨设置')
          .fontSize(18).fontWeight(FontWeight.Bold)
          .fontColor(this.themeText).margin({ bottom: 12 })

        Text('名称').fontSize(13).fontColor(this.themeSubText)
          .margin({ bottom: 4 })
        TextInput({ text: this.editName, placeholder: '音轨名称' })
          .onChange((v: string) => {
            this.editName = v;
          })
          .backgroundColor(this.themeCard)
          .fontColor(this.themeText)
          .width('100%')

        Text('颜色').fontSize(13).fontColor(this.themeSubText)
          .margin({ top: 12, bottom: 6 })
        Flex({ wrap: FlexWrap.Wrap }) {
          ForEach(TRACK_PALETTE, (c: number) => {
            Row()
              .width(34).height(34).borderRadius(17)
              .backgroundColor(argbToString(c))
              .margin(5)
              .border({
                width: this.editColor === c ? 3 : 0,
                color: this.themeText,
              })
              .onClick(() => {
                this.editColor = c;
              })
          }, (c: number) => `c${c}`)
        }.width('100%')

        Divider().color(this.themeSubText).margin({ top: 8, bottom: 8 })
        Text('实时效果（录音监听与回放都会应用）')
          .fontSize(13).fontColor(this.themeSubText)

        this.fxRow('压缩', FX_COMPRESSOR,
          ['阈值dB', '比率', '补偿dB'],
          (i: number): number => {
            if (i === 0) {
              return this.editFx.comp.thresholdDb;
            } else if (i === 1) {
              return this.editFx.comp.ratio;
            }
            return this.editFx.comp.makeupDb;
          },
          [-60, 1, 0], [0, 20, 24],
          (i: number, v: number) => {
            this.copyFxWith((s: FxSettings) => {
              if (i === 0) {
                s.comp.thresholdDb = v;
              } else if (i === 1) {
                s.comp.ratio = v;
              } else {
                s.comp.makeupDb = v;
              }
            });
          })

        this.fxRow('失真', FX_DISTORTION,
          ['驱动', '干湿'],
          (i: number): number => {
            return i === 0 ? this.editFx.dist.drive : this.editFx.dist.mix;
          },
          [0, 0], [1, 1],
          (i: number, v: number) => {
            this.copyFxWith((s: FxSettings) => {
              if (i === 0) {
                s.dist.drive = v;
              } else {
                s.dist.mix = v;
              }
            });
          })

        this.fxRow('Chorus', FX_CHORUS,
          ['速率Hz', '深度', '干湿'],
          (i: number): number => {
            if (i === 0) {
              return this.editFx.chorus.rate;
            } else if (i === 1) {
              return this.editFx.chorus.depth;
            }
            return this.editFx.chorus.mix;
          },
          [0.1, 0, 0], [5, 1, 1],
          (i: number, v: number) => {
            this.copyFxWith((s: FxSettings) => {
              if (i === 0) {
                s.chorus.rate = v;
              } else if (i === 1) {
                s.chorus.depth = v;
              } else {
                s.chorus.mix = v;
              }
            });
          })

        this.fxRow('Reverb', FX_REVERB,
          ['空间', '阻尼', '干湿'],
          (i: number): number => {
            if (i === 0) {
              return this.editFx.reverb.room;
            } else if (i === 1) {
              return this.editFx.reverb.damp;
            }
            return this.editFx.reverb.mix;
          },
          [0, 0, 0], [1, 1, 1],
          (i: number, v: number) => {
            this.copyFxWith((s: FxSettings) => {
              if (i === 0) {
                s.reverb.room = v;
              } else if (i === 1) {
                s.reverb.damp = v;
              } else {
                s.reverb.mix = v;
              }
            });
          })

        Row({ space: 12 }) {
          Button('取消')
            .layoutWeight(1)
            .backgroundColor(this.themeCard)
            .fontColor(this.themeText)
            .onClick(() => {
              this.controller.close();
            })
          Button('保存')
            .layoutWeight(1)
            .backgroundColor(this.themePrimary)
            .fontColor('#FFFFFF')
            .onClick(() => {
              this.saveAll();
            })
        }.margin({ top: 14 })

        Button('删除音轨')
          .width('100%')
          .fontSize(15)
          .fontColor('#FF4D4F')
          .backgroundColor(Color.Transparent)
          .border({ width: 1, color: '#FF4D4F', radius: 24 })
          .margin({ top: 10 })
          .onClick(() => {
            this.confirmDelete();
          })
      }
      .padding(16)
      .width('100%')
    }
    .constraintSize({ maxHeight: '80%' })
    .backgroundColor(this.themeCard)
    .borderRadius(16)
  }
}

@Entry
@Component
struct Index {
  // ---- 主题 ----
  @StorageProp('themeBg') themeBg: string = '#101014';
  @StorageProp('themeCard') themeCard: string = '#1C1C22';
  @StorageProp('themePrimary') themePrimary: string = '#3D6AFF';
  @StorageProp('themeText') themeText: string = '#F2F2F7';
  @StorageProp('themeSubText') themeSubText: string = '#8E8E93';
  @StorageProp('themeRecord') themeRecord: string = '#FF3B30';

  // ---- 设置 ----
  @StorageProp('countdownSec') countdownSec: number = 3;
  @StorageProp('bpm') bpm: number = 120;

  // ---- 状态 ----
  @State tracks: TrackInfo[] = [];
  @State trackPages: TrackSlot[][] = [[]];
  @State playState: number = STATE_STOPPED;
  @State posSec: number = 0;
  @State durationSec: number = 0;
  @State recordingTrackId: number = -1;
  @State selectedTrackId: number = -1;
  @State countdownRemain: number = 0;
  @State metronomeOn: boolean = false;
  @State groupIndex: number = 0;
  @State scrubbing: boolean = false;

  // 编辑音轨弹窗
  @State editTrackId: number = -1;
  @State editName: string = '';
  @State editColor: number = 0xFF3D6AFF;
  @State editFx: FxSettings = defaultFxSettings();

  private pollTimerId: number = -1;
  private trackPollCount: number = 0;
  private lastTracksSig: string = '';
  private countdownTimerId: number = -1;
  private lastTapTime: number = 0;
  private lastTapTrackId: number = -1;
  private longPressJustFired: boolean = false;

  editDialogCtl: CustomDialogController = new CustomDialogController({
    builder: TrackEditDialog({
      editTrackId: $editTrackId,
      editName: $editName,
      editColor: $editColor,
      editFx: $editFx,
      onSaved: (): void => {
        this.refreshTracksNow();
      },
      onDeleted: (): void => {
        // 被删音轨可能是当前选中轨，清除选中并刷新列表
        this.selectedTrackId = -1;
        this.refreshTracksNow();
      },
    }),
    autoCancel: true,
    alignment: DialogAlignment.Center,
  });

  bpmDialogCtl: CustomDialogController = new CustomDialogController({
    builder: BpmDialog({
      onDone: (): void => {
        daw.setMetronome(this.metronomeOn, this.bpm);
      },
    }),
    autoCancel: true,
    alignment: DialogAlignment.Center,
  });

  aboutToAppear(): void {
    this.refreshTracksNow();
    this.refreshMetronome();
    this.pollTimerId = setInterval(() => {
      this.tick();
    }, 33);
  }

  aboutToDisappear(): void {
    if (this.pollTimerId >= 0) {
      clearInterval(this.pollTimerId);
    }
    if (this.countdownTimerId >= 0) {
      clearInterval(this.countdownTimerId);
    }
  }

  tick(): void {
    const st: TransportStateInfo = daw.getState();
    this.playState = st.state;
    if (this.recordingTrackId !== st.recordingTrackId) {
      // 录音轨变化（开始/结束）：REC 标记与边框由音轨卡片 key 携带，
      // 需重建 trackPages 引用才会驱动外层 ForEach 重估 key
      this.recordingTrackId = st.recordingTrackId;
      this.buildPages();
    }
    if (!this.scrubbing) {
      this.posSec = st.positionSec;
    }
    this.durationSec = st.durationSec;
    this.trackPollCount++;
    if (this.trackPollCount % 8 === 0) {
      this.refreshTracks();
    }
  }

  refreshTracks(): void {
    this.tracks = daw.getTracks();
    this.buildPages();
    this.logTracksDebug();
  }

  // 调试：音轨列表刷新自检（签名变化时打印一次，避免每 266ms 刷屏）
  // 过滤：hilog | grep -E "DawEngine|DawNapi|DawUI"
  logTracksDebug(): void {
    const n: number = this.tracks.length;
    const pages: number = this.trackPages.length;
    const sig: string = `${n}|${pages}|${this.selectedTrackId}|${this.recordingTrackId}`;
    if (sig === this.lastTracksSig) {
      return;
    }
    this.lastTracksSig = sig;
    let first: string = 'none';
    if (n > 0) {
      first = `id=${this.tracks[0].id} dur=${this.tracks[0].durationSec.toFixed(1)}`;
    }
    hilog.info(LOG_DOMAIN, LOG_TAG,
      'refreshTracks n=%{public}d pages=%{public}d sel=%{public}d rec=%{public}d first[%{public}s]',
      n, pages, this.selectedTrackId, this.recordingTrackId, first);
  }

  refreshTracksNow(): void {
    this.refreshTracks();
    this.trackPollCount = 0;
  }

  // 一组 4 轨，不足补空位
  buildPages(): void {
    const pages: TrackSlot[][] = [];
    const count: number = this.tracks.length;
    const pageCount: number = Math.max(1, Math.ceil(count / 4));
    for (let p = 0; p < pageCount; p++) {
      const slots: TrackSlot[] = [];
      for (let i = 0; i < 4; i++) {
        const idx: number = p * 4 + i;
        slots.push(idx < count ? this.tracks[idx] : null);
      }
      pages.push(slots);
    }
    this.trackPages = pages;
    if (this.groupIndex > pageCount - 1) {
      this.groupIndex = pageCount - 1;
    }
  }

  refreshMetronome(): void {
    this.metronomeOn = AppStorage.get<boolean>('metronomeOn') === true;
  }

  // ---------------- 录音 ----------------

  async ensureMicPermission(): Promise<boolean> {
    try {
      const ctx = getContext(this) as common.UIAbilityContext;
      const mgr = abilityAccessCtrl.createAtManager();
      const res = await mgr.requestPermissionsFromUser(ctx, MIC_PERMISSIONS);
      const results: number[] = res.authResults;
      for (let i = 0; i < results.length; i++) {
        if (results[i] === 0) {
          return true;
        }
      }
      return false;
    } catch (e) {
      console.error(`request mic permission failed: ${JSON.stringify(e)}`);
      return false;
    }
  }

  async startRecordFlow(): Promise<void> {
    if (this.playState === STATE_RECORDING) {
      return;
    }
    if (this.countdownRemain > 0) {
      return; // 倒计时中忽略
    }
    const granted: boolean = await this.ensureMicPermission();
    if (!granted) {
      promptAction.showToast({ message: '需要麦克风权限才能录音' });
      return;
    }
    if (this.countdownSec > 0) {
      this.countdownRemain = this.countdownSec;
      this.countdownTimerId = setInterval(() => {
        this.countdownRemain--;
        if (this.countdownRemain <= 0) {
          if (this.countdownTimerId >= 0) {
            clearInterval(this.countdownTimerId);
            this.countdownTimerId = -1;
          }
          this.countdownRemain = 0;
          this.doStartRecord();
        }
      }, 1000);
    } else {
      this.doStartRecord();
    }
  }

  cancelCountdown(): void {
    if (this.countdownTimerId >= 0) {
      clearInterval(this.countdownTimerId);
      this.countdownTimerId = -1;
    }
    this.countdownRemain = 0;
  }

  doStartRecord(): void {
    // selectedTrackId >= 0 → 重录该轨；否则新轨
    const ok: boolean = daw.startRecording(this.selectedTrackId);
    if (!ok) {
      promptAction.showToast({ message: `录音启动失败: ${daw.getLastError()}` });
    }
    this.selectedTrackId = -1;
    this.refreshTracksNow();
  }

  // ---------------- 走带 ----------------

  onTransportClick(): void {
    switch (this.playState) {
      case STATE_STOPPED:
        daw.play();
        break;
      case STATE_PLAYING:
      case STATE_RECORDING:
        daw.pause(); // 录音中暂停 = 结束录音并提交
        break;
      case STATE_PAUSED:
        daw.play(); // 继续播放完整录音
        break;
      default:
        break;
    }
  }

  onJumpToStart(): void {
    daw.seek(0);
  }

  onMetronomeClick(): void {
    const next: boolean = !this.metronomeOn;
    AppStorage.setOrCreate('metronomeOn', next);
    this.metronomeOn = next;
    daw.setMetronome(next, this.bpm);
  }

  // ---------------- 音轨手势 ----------------

  onCardClick(t: TrackInfo): void {
    const now: number = Date.now();
    const tapInterval: number = t.id === this.lastTapTrackId ? now - this.lastTapTime : -1;
    if (t.id === this.lastTapTrackId && tapInterval < 280) {
      // 双击：切换播放模式（循环/播完即止）；选中已在第一击生效，保持不变
      hilog.info(LOG_DOMAIN, LOG_TAG,
        'onCardClick doubleTap id=%{public}d interval=%{public}dms loop->%{public}d',
        t.id, tapInterval, t.loop ? 0 : 1);
      this.lastTapTime = 0;
      this.lastTapTrackId = -1;
      daw.setTrackLoop(t.id, !t.loop);
      this.refreshTracksNow();
    } else {
      // 单击立即选中。原实现 setTimeout(290ms) 等待可能的双击再选中，
      // 是选中"不跟手"的主因（docs/plan/实施中/音轨Mute-Solo互斥与选中延迟优化方案.md）。
      // 双击判定改由 lastTapTime 窗口独立完成：双击 = 第一击已选中 + 第二击切循环。
      hilog.info(LOG_DOMAIN, LOG_TAG,
        'onCardClick singleTap id=%{public}d interval=%{public}dms', t.id, tapInterval);
      this.lastTapTime = now;
      this.lastTapTrackId = t.id;
      if (this.selectedTrackId !== t.id) {
        this.selectedTrackId = t.id;
        // 选中态由卡片 key 携带，重建 trackPages 引用以驱动外层 ForEach 更新
        this.buildPages();
        promptAction.showToast({ message: '已选中音轨，长按录音键将重录此轨' });
      }
    }
  }

  onCardLongPress(t: TrackInfo): void {
    this.editTrackId = t.id;
    this.editName = t.name;
    this.editColor = t.color;
    this.editFx = t.fx;
    this.editDialogCtl.open();
  }

  onCardPan(t: TrackInfo, offsetY: number): void {
    if (offsetY > 30) {
      daw.setTrackMute(t.id, !t.mute);
    } else if (offsetY < -30) {
      daw.setTrackSolo(t.id, !t.solo);
    } else {
      return;
    }
    this.refreshTracksNow();
  }

  // ---------------- UI 构建 ----------------

  @Builder
  TrackCard(t: TrackSlot, slotIndex: number) {
    if (t === null) {
      Column() {
        Text('＋').fontSize(30).fontColor(this.themeSubText)
        Text('空音轨').fontSize(12).fontColor(this.themeSubText)
        Text('长按录音键在新轨录音').fontSize(10).fontColor(this.themeSubText)
          .margin({ top: 2 })
      }
      .width('100%').height('100%')
      .justifyContent(FlexAlign.Center)
      .border({ width: 1.5, color: this.themeSubText, radius: 16, style: BorderStyle.Dashed })
      .opacity(0.55)
      .onClick(() => {
        promptAction.showToast({ message: '不选中任何音轨时，长按录音键即在新轨录音' });
      })
    } else {
      Column() {
        Row() {
          Row()
            .width(6).height(38).borderRadius(3)
            .backgroundColor(argbToString(t.color))
          Text(t.name === '' ? `音轨 ${t.id + 1}` : t.name)
            .fontSize(15).fontWeight(FontWeight.Medium)
            .fontColor(this.themeText)
            .margin({ left: 10 })
            .maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis })
          Blank()
          Text(formatTime(t.durationSec))
            .fontSize(11).fontColor(this.themeSubText)
        }.width('100%')

        Blank()

        Row() {
          if (t.mute) {
            Text('M')
              .fontSize(11).fontColor('#FFFFFF')
              .backgroundColor('#808080')
              .borderRadius(6).padding({ left: 6, right: 6, top: 2, bottom: 2 })
              .margin({ right: 6 })
          }
          if (t.solo) {
            Text('S')
              .fontSize(11).fontColor('#FFFFFF')
              .backgroundColor(this.themePrimary)
              .borderRadius(6).padding({ left: 6, right: 6, top: 2, bottom: 2 })
              .margin({ right: 6 })
          }
          Blank()
          if (t.loop) {
            Text('⟳ 循环') // 循环水印
              .fontSize(26).fontWeight(FontWeight.Bold)
              .fontColor(argbToString(t.color))
              .opacity(0.28)
          }
          if (this.recordingTrackId === t.id) {
            Text('● REC')
              .fontSize(11).fontColor(this.themeRecord)
              .fontWeight(FontWeight.Bold)
          }
        }.width('100%')
      }
      .width('100%').height('100%')
      .padding(12)
      .borderRadius(16)
      .backgroundColor(this.themeCard)
      .border({
        // 常驻 2px 边框只切颜色（透明↔蓝/红）。ArkUI 盒模型下 border 挤占内容区，
        // 宽度 0↔2 变化会让选中时卡片内容重排（观感"字变小"）；恒定宽度则零重排
        width: 2,
        color: this.recordingTrackId === t.id ? this.themeRecord :
          (this.selectedTrackId === t.id ? this.themePrimary : Color.Transparent),
      })
      .onClick(() => {
        this.onCardClick(t);
      })
      .gesture(GestureGroup(GestureMode.Parallel,
        LongPressGesture({ repeat: false, duration: 450 })
          .onAction(() => {
            this.onCardLongPress(t);
          }),
        PanGesture({ fingers: 1, direction: PanDirection.Vertical, distance: 30 })
          .onActionEnd((event: GestureEvent) => {
            this.onCardPan(t, event.offsetY);
          })
      ))
    }
  }

  @Builder
  TransportButton() {
    Column() {
      if (this.playState === STATE_RECORDING) {
        Text('■').fontSize(34).fontColor(this.themeRecord)
      } else if (this.playState === STATE_PLAYING) {
        Text('⏸').fontSize(30).fontColor(this.themePrimary)
      } else {
        Text('▶').fontSize(30).fontColor(this.themePrimary)
      }
    }
    .width(76).height(76).borderRadius(38)
    .justifyContent(FlexAlign.Center)
    .backgroundColor(this.playState === STATE_RECORDING ? this.themeCard : this.themePrimary)
    .border({
      width: 3,
      color: this.playState === STATE_RECORDING ? this.themeRecord : Color.Transparent,
    })
    .shadow({ radius: 8, color: 'rgba(0,0,0,0.35)', offsetY: 2 })
    .gesture(GestureGroup(GestureMode.Exclusive,
      LongPressGesture({ repeat: false, duration: 550 })
        .onAction(() => {
          this.longPressJustFired = true;
          this.startRecordFlow();
          // 长按抬手可能伴随一次合成 tap：只吞紧邻的一次；600ms 超时兜底复位，
          // 否则其后第一次真实点击（如停录音）会被吞掉（真机实测 5 分钟内点停无效）
          setTimeout(() => {
            this.longPressJustFired = false;
          }, 600);
        }),
      TapGesture()
        .onAction(() => {
          if (this.longPressJustFired) {
            this.longPressJustFired = false;
            return;
          }
          if (this.countdownRemain > 0) {
            this.cancelCountdown();
            return;
          }
          this.onTransportClick();
        })
    ))
  }

  @Builder
  CountdownOverlay() {
    Column() {
      Text('即将开始录音')
        .fontSize(16).fontColor(this.themeText)
      Text(`${this.countdownRemain}`)
        .fontSize(72).fontWeight(FontWeight.Bold)
        .fontColor(this.themeRecord)
      Text('点按任意处取消')
        .fontSize(12).fontColor(this.themeSubText)
    }
    .width('100%').height('100%')
    .justifyContent(FlexAlign.Center)
    .backgroundColor('rgba(0,0,0,0.55)')
    .onClick(() => {
      this.cancelCountdown();
    })
  }

  build() {
    Stack() {
      Column() {
        // 顶栏
        Row() {
          Text('多轨录音DAW')
            .fontSize(18).fontWeight(FontWeight.Bold)
            .fontColor(this.themeText)
          Blank()
          Text(`组 ${this.groupIndex + 1}/${this.trackPages.length}`)
            .fontSize(12).fontColor(this.themeSubText)
            .margin({ right: 12 })
          Text('⚙')
            .fontSize(22).fontColor(this.themeText)
            .onClick(() => {
              router.pushUrl({ url: 'pages/SettingsPage' });
            })
        }
        .width('100%')
        .padding({ left: 16, right: 16, top: 8, bottom: 8 })

        // 音轨区（左右滑切换组）
        Swiper() {
          ForEach(this.trackPages, (page: TrackSlot[], pi: number) => {
            Grid() {
              ForEach(page, (t: TrackSlot, si: number) => {
                GridItem() {
                  this.TrackCard(t, si)
                }
              }, (t: TrackSlot, si: number) => {
                if (t === null) {
                  return `empty_${pi}_${si}`;
                }
                return `t${t.id}_${t.mute ? 1 : 0}${t.solo ? 1 : 0}${t.loop ? 1 : 0}_${t.name}_${t.color}_${t.durationSec.toFixed(1)}_${this.selectedTrackId === t.id ? 1 : 0}_${this.recordingTrackId === t.id ? 1 : 0}`;
              })
            }
            .columnsTemplate('1fr 1fr')
            .rowsTemplate('1fr 1fr')
            .columnsGap(12)
            .rowsGap(12)
            .padding(16)
            .width('100%')
            .height('100%')
          }, (page: TrackSlot[], pi: number) => {
            // 【关键】key 必须携带页面全量内容签名：
            // 旧写法 `page${pi}_${page.length}` 恒为 page0_4（补空槽使 length 恒 4），
            // ArkUI ForEach 的 diff 只认 key，key 不变则 itemGenerator 不重跑、
            // 内层拿到的永远是首次创建的旧数组 —— 音轨区 UI 冻结在首次快照
            // （表现为：录音新增轨/属性变化后列表不更新）。
            // selected/rec 也拼入：二者变化时经 buildPages() 重建引用驱动 diff。
            const sig: string = page.map((t: TrackSlot) => {
              if (t === null) {
                return 'e';
              }
              return `${t.id}.${t.mute ? 1 : 0}${t.solo ? 1 : 0}${t.loop ? 1 : 0}.${t.name}.${t.color}.${t.durationSec.toFixed(1)}`;
            }).join('_');
            return `page${pi}_${sig}_${this.selectedTrackId}_${this.recordingTrackId}`;
          })
        }
        .indicator(false)
        .loop(false)
        .layoutWeight(1)
        .onChange((idx: number) => {
          this.groupIndex = idx;
        })

        // 状态行
        Row() {
          Text(this.stateLabel())
            .fontSize(13).fontWeight(FontWeight.Medium)
            .fontColor(this.playState === STATE_RECORDING ? this.themeRecord : this.themePrimary)
          Text(` ${formatTime(this.posSec)} / ${formatTime(this.durationSec)}`)
            .fontSize(13).fontColor(this.themeSubText)
        }
        .width('100%')
        .padding({ left: 20, right: 20, bottom: 6 })

        // 走带区
        Row() {
          Column() {
            Text('⏮').fontSize(26).fontColor(this.themeText)
            Text('开头').fontSize(10).fontColor(this.themeSubText)
          }
          .width(72)
          .alignItems(HorizontalAlign.Center)
          .onClick(() => {
            this.onJumpToStart();
          })

          Blank()
          this.TransportButton()
          Blank()

          Column() {
            Text('🥁').fontSize(26)
              .opacity(this.metronomeOn ? 1 : 0.4)
            Text(`${this.bpm} BPM`)
              .fontSize(10)
              .fontColor(this.metronomeOn ? this.themePrimary : this.themeSubText)
          }
          .width(72)
          .alignItems(HorizontalAlign.Center)
          .gesture(GestureGroup(GestureMode.Exclusive,
            LongPressGesture({ repeat: false, duration: 500 })
              .onAction(() => {
                this.bpmDialogCtl.open();
              }),
            TapGesture()
              .onAction(() => {
                this.onMetronomeClick();
              })
          ))
        }
        .width('100%')
        .padding({ left: 16, right: 16, bottom: 4 })

        // 播放条（最底部）
        Row() {
          Slider({
            value: this.posSec,
            min: 0,
            max: Math.max(this.durationSec, 0.1),
            step: 0.05,
          })
            .selectedColor(this.themePrimary)
            .trackColor(this.themeSubText)
            .blockColor(this.themePrimary)
            .layoutWeight(1)
            .enabled(this.playState !== STATE_RECORDING)
            .onChange((value: number, mode: SliderChangeMode) => {
              if (mode === SliderChangeMode.Begin) {
                this.scrubbing = true;
              }
              if (mode === SliderChangeMode.End || mode === SliderChangeMode.Click) {
                daw.seek(value);
                this.posSec = value;
                this.scrubbing = false;
              }
            })
        }
        .width('100%')
        .padding({ left: 16, right: 16, bottom: 10 })
      }
      .width('100%').height('100%')
      .backgroundColor(this.themeBg)

      if (this.countdownRemain > 0) {
        this.CountdownOverlay()
      }
    }
    .width('100%').height('100%')
  }

  stateLabel(): string {
    switch (this.playState) {
      case STATE_PLAYING:
        return '播放中';
      case STATE_RECORDING:
        return '录音中';
      case STATE_PAUSED:
        return '已暂停';
      default:
        return '停止';
    }
  }
}
