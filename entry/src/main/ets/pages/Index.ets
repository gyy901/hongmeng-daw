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
import { TrackVM } from '../model/TrackVM';
import { BpmDialog } from './BpmDialog';

const MIC_PERMISSIONS: Permissions[] = ['ohos.permission.MICROPHONE'];

// 调试日志：与原生引擎同 domain，一并过滤：hilog | grep -E "DawEngine|DawNapi|DawUI"
const LOG_DOMAIN: number = 0x3200;
const LOG_TAG: string = 'DawUI';

// selectedTrackId 三态哨兵：-1 无选中 / -2 空轨位幻影选中 / ≥0 真实音轨 id。
// -2 时引擎 startRecording(<0) 统一走新建音轨分支（daw_engine.cpp StartRecording），
// 录音目标判断无需任何幻影分支映射（docs/plan/已完成/音轨再点取消选中与空轨位新建音轨方案.md）
const SELECT_NONE: number = -1;
const SELECT_NEW_TRACK: number = -2;

// 走带按钮长按录音引导：阶段 / 与 LongPressGesture 共用的阈值 / 录音引导展示时长
const GUIDE_NONE: number = 0;
const GUIDE_HOLD: number = 1;
const GUIDE_RECORDING: number = 2;
const HOLD_MS: number = 550;
const RECORD_GUIDE_MS: number = 3000;

// 音轨槽位：TrackVM（V2 观测视图模型）或 null（空位）
type TrackSlot = TrackVM | null;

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
            this.applyEffect(index);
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
                this.applyEffect(index); // 拖动过程实时生效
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

  // 即时保存：任何修改直接进引擎生效，无取消/保存按钮（docs/plan/实施中/音轨设置
  // 即时保存与播完自动停止后再播从头方案.md）。引擎 Setter 均为短临界区，可随
  // onChange/拖动高频调用；onSaved → refreshTracksNow 让卡片即时同步。
  applyName(v: string): void {
    this.editName = v;
    daw.setTrackName(this.editTrackId, v);
    this.onSaved();
  }

  applyColor(c: number): void {
    this.editColor = c;
    daw.setTrackColor(this.editTrackId, c);
    this.onSaved();
  }

  // copyFxWith 已重建 editFx（整体替换保证弹窗内响应式），此处取最新值下发引擎。
  // 滑杆拖动过程实时生效（可边拖边试听）；VM.fx 无 @Trace 观测、卡片不渲染 fx，
  // 故不逐次 onSaved，交由 264ms 轮询同步快照
  applyEffect(index: number): void {
    daw.setEffect(this.editTrackId, index, this.editFx.enabled[index], this.editFx);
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
          .fontColor(this.themeText).margin({ bottom: 4 })
        Text('修改即生效，点击卡片外区域完成')
          .fontSize(12).fontColor(this.themeSubText)
          .margin({ bottom: 12 })

        Text('名称').fontSize(13).fontColor(this.themeSubText)
          .margin({ bottom: 4 })
        TextInput({ text: this.editName, placeholder: '音轨名称' })
          .onChange((v: string) => {
            this.applyName(v); // 每键入一次即生效，卡片名实时变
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
                this.applyColor(c); // 点选即生效，卡片色实时变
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

        Button('删除音轨')
          .width('100%')
          .fontSize(15)
          .fontColor('#FF4D4F')
          .backgroundColor(Color.Transparent)
          .border({ width: 1, color: '#FF4D4F', radius: 24 })
          .margin({ top: 14 })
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
  // vms 为音轨数据源：轮询按 id 就地更新 @Trace 字段（直通通知对应卡片），
  // 不换对象引用；trackPages 仅承载分页结构，外层 ForEach key 只含成员签名
  @State vms: TrackVM[] = [];
  @State trackPages: TrackSlot[][] = [[]];
  @State playState: number = STATE_STOPPED;
  @State posSec: number = 0;
  @State durationSec: number = 0;
  @State recordingTrackId: number = -1;
  // 选中真相源：SELECT_NONE / SELECT_NEW_TRACK / 真实轨 id（见文件顶部哨兵常量说明）
  @State selectedTrackId: number = SELECT_NONE;
  @State countdownRemain: number = 0;
  @State metronomeOn: boolean = false;
  @State groupIndex: number = 0;
  @State scrubbing: boolean = false;
  // 走带按钮长按引导：阶段（NONE/HOLD/RECORDING）与按住进度 0..1（外圈环形进度）
  @State guidePhase: number = GUIDE_NONE;
  @State holdProgress: number = 0;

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
  private recordGuideTimerId: number = -1;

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
        // 被删音轨可能是当前选中轨，清除选中（含空轨位 armed 态）并刷新列表
        this.selectedTrackId = SELECT_NONE;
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
    this.clearRecordGuideTimer();
  }

  tick(): void {
    const st: TransportStateInfo = daw.getState();
    this.playState = st.state;
    if (this.recordingTrackId !== st.recordingTrackId) {
      // 录音轨变化（开始/结束）：REC 标记走 VM 镜像直通通知，不再依赖 key 重建
      this.recordingTrackId = st.recordingTrackId;
      this.syncSelectionFlags();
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
    this.syncVMs(daw.getTracks());
    this.buildPages();
    this.syncSelectionFlags();
    this.logTracksDebug();
  }

  // 引擎 TrackInfo → 就地同步进既有 VM（按 id 匹配）：新增轨建 VM、删除轨清 VM。
  // VM 对象引用保持稳定，@Trace 字段变化由 V2 观测直通通知对应卡片，不经 ForEach 重建
  syncVMs(infos: TrackInfo[]): void {
    for (const info of infos) {
      let vm = this.findVM(info.id);
      if (vm === undefined) {
        vm = new TrackVM(info.id);
        this.vms.push(vm); // @State 数组 push/splice 可观测，成员变化驱动分页重建
      }
      vm.syncFrom(info);
    }
    for (let i = this.vms.length - 1; i >= 0; i--) {
      const id: number = this.vms[i].id;
      let found: boolean = false;
      for (const info of infos) {
        if (info.id === id) {
          found = true;
          break;
        }
      }
      if (!found) {
        this.vms.splice(i, 1);
      }
    }
  }

  findVM(id: number): TrackVM | undefined {
    for (const vm of this.vms) {
      if (vm.id === id) {
        return vm;
      }
    }
    return undefined;
  }

  // selected/recording 镜像进 VM：卡片边框与 REC 标记读 VM 字段，
  // @Trace 直通通知，选中/录音切换只重绘对应卡片，不再整页重建
  syncSelectionFlags(): void {
    for (const vm of this.vms) {
      vm.selected = vm.id === this.selectedTrackId;
      vm.recording = vm.id === this.recordingTrackId;
    }
  }

  // 调试：音轨列表刷新自检（签名变化时打印一次，避免每 266ms 刷屏）
  // 过滤：hilog | grep -E "DawEngine|DawNapi|DawUI"
  logTracksDebug(): void {
    const n: number = this.vms.length;
    const pages: number = this.trackPages.length;
    const sig: string = `${n}|${pages}|${this.selectedTrackId}|${this.recordingTrackId}`;
    if (sig === this.lastTracksSig) {
      return;
    }
    this.lastTracksSig = sig;
    let first: string = 'none';
    if (n > 0) {
      first = `id=${this.vms[0].id} dur=${this.vms[0].durationSec.toFixed(1)}`;
    }
    hilog.info(LOG_DOMAIN, LOG_TAG,
      'refreshTracks n=%{public}d pages=%{public}d sel=%{public}d rec=%{public}d first[%{public}s]',
      n, pages, this.selectedTrackId, this.recordingTrackId, first);
  }

  refreshTracksNow(): void {
    this.refreshTracks();
    this.trackPollCount = 0;
  }

  // 一组 4 轨，不足补空位（仅分页结构；成员变化时外层 ForEach 按成员签名重建）
  buildPages(): void {
    const pages: TrackSlot[][] = [];
    const count: number = this.vms.length;
    const pageCount: number = Math.max(1, Math.ceil(count / 4));
    for (let p = 0; p < pageCount; p++) {
      const slots: TrackSlot[] = [];
      for (let i = 0; i < 4; i++) {
        const idx: number = p * 4 + i;
        slots.push(idx < count ? this.vms[idx] : null);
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
      this.hideRecordGuide();
      promptAction.showToast({ message: '需要麦克风权限才能录音' });
      return;
    }
    if (this.countdownSec > 0) {
      // 离开按住阶段：气泡收起，交给既有倒计时覆盖层做视觉引导
      this.guidePhase = GUIDE_NONE;
      this.holdProgress = 0;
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
    // selectedTrackId >= 0 → 重录该轨；<0（SELECT_NONE / SELECT_NEW_TRACK）→ 引擎新建音轨
    const ok: boolean = daw.startRecording(this.selectedTrackId);
    if (ok) {
      this.showRecordingGuide();
    } else {
      this.hideRecordGuide();
      promptAction.showToast({ message: `录音启动失败: ${daw.getLastError()}` });
    }
    this.selectedTrackId = SELECT_NONE;
    this.refreshTracksNow();
  }

  // ---------------- 走带 ----------------

  clearRecordGuideTimer(): void {
    if (this.recordGuideTimerId >= 0) {
      clearTimeout(this.recordGuideTimerId);
      this.recordGuideTimerId = -1;
    }
  }

  hideRecordGuide(): void {
    this.clearRecordGuideTimer();
    this.guidePhase = GUIDE_NONE;
    this.holdProgress = 0;
  }

  // 按下立即出现"继续按住"气泡并启动 550ms 环形进度；抬起/取消时若仍在按住阶段则收起
  onTransportTouch(event: TouchEvent): void {
    if (event.type === TouchType.Down) {
      if (this.playState === STATE_RECORDING || this.countdownRemain > 0) {
        return;
      }
      this.clearRecordGuideTimer();
      this.guidePhase = GUIDE_HOLD;
      this.holdProgress = 0;
      this.getUIContext().animateTo({ duration: HOLD_MS, curve: Curve.Linear }, () => {
        this.holdProgress = 1;
      });
      hilog.info(LOG_DOMAIN, LOG_TAG, 'recordGuide hold start duration=%{public}dms', HOLD_MS);
    } else if (event.type === TouchType.Up || event.type === TouchType.Cancel) {
      if (this.guidePhase === GUIDE_HOLD) {
        hilog.info(LOG_DOMAIN, LOG_TAG, 'recordGuide hold cancel event=%{public}d', event.type);
        this.guidePhase = GUIDE_NONE;
        this.holdProgress = 0;
      }
    }
  }

  // 录音真正开始后短时展示操作引导，随后自动收起；常驻录音指示（红圈/REC/顶栏）不受影响
  showRecordingGuide(): void {
    this.clearRecordGuideTimer();
    this.guidePhase = GUIDE_RECORDING;
    this.holdProgress = 0;
    this.recordGuideTimerId = setTimeout(() => {
      this.recordGuideTimerId = -1;
      if (this.guidePhase === GUIDE_RECORDING) {
        this.guidePhase = GUIDE_NONE;
        hilog.info(LOG_DOMAIN, LOG_TAG, 'recordGuide auto hide after %{public}dms', RECORD_GUIDE_MS);
      }
    }, RECORD_GUIDE_MS);
    hilog.info(LOG_DOMAIN, LOG_TAG, 'recordGuide recording shown duration=%{public}dms', RECORD_GUIDE_MS);
  }

  onTransportClick(): void {
    switch (this.playState) {
      case STATE_STOPPED:
        daw.play();
        break;
      case STATE_PLAYING:
      case STATE_RECORDING:
        this.hideRecordGuide();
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

  onCardClick(t: TrackVM): void {
    const now: number = Date.now();
    const tapInterval: number = t.id === this.lastTapTrackId ? now - this.lastTapTime : -1;
    if (t.id === this.lastTapTrackId && tapInterval < 280) {
      // 双击：切换播放模式（循环/播完即止）。选中态净不变：再点取消交互后，已选中轨的
      // 第一击会先取消选中，此处还原，使双击 = 只切循环（原语义"选中已在第一击生效"
      // 的对偶：未选中轨双击第一击选中，同样选中态不变）
      hilog.info(LOG_DOMAIN, LOG_TAG,
        'onCardClick doubleTap id=%{public}d interval=%{public}dms loop->%{public}d',
        t.id, tapInterval, t.loop ? 0 : 1);
      this.lastTapTime = 0;
      this.lastTapTrackId = -1;
      if (this.selectedTrackId !== t.id) {
        this.selectedTrackId = t.id;
        this.syncSelectionFlags();
      }
      daw.setTrackLoop(t.id, !t.loop);
      this.refreshTracksNow();
    } else {
      // 单击立即生效。原实现 setTimeout(290ms) 等待可能的双击再选中，
      // 是选中"不跟手"的主因（docs/plan/实施中/音轨Mute-Solo互斥与选中延迟优化方案.md）。
      // 双击判定改由 lastTapTime 窗口独立完成。
      // 再点已选中轨 = 取消选择：双击切循环的第一击、或误触/查看性点击都会留下
      // 选中态，此后长按录音键会重录（引擎 ClearAndPad 清空该轨）——无取消路径时
      // 已录内容被静默覆盖（docs/plan/已完成/音轨再点取消选中与空轨位新建音轨方案.md）。
      hilog.info(LOG_DOMAIN, LOG_TAG,
        'onCardClick singleTap id=%{public}d interval=%{public}dms', t.id, tapInterval);
      this.lastTapTime = now;
      this.lastTapTrackId = t.id;
      if (this.selectedTrackId === t.id) {
        this.selectedTrackId = SELECT_NONE;
        // 取消标记镜像进 VM：该卡边框直通恢复透明，零节点重建
        this.syncSelectionFlags();
        promptAction.showToast({ message: '已取消选中：长按录音键将在新轨录音' });
      } else {
        this.selectedTrackId = t.id;
        // 选中标记镜像进 VM：新旧两张卡边框直通更新，零节点重建（同时清除空轨位 armed 态）
        this.syncSelectionFlags();
        promptAction.showToast({ message: '已选中音轨，长按录音键将重录此轨' });
      }
    }
  }

  // 空轨位点击：幻影选中/取消（selectedTrackId = SELECT_NEW_TRACK 哨兵）。
  // 方案 B：建轨延迟到录音开始，引擎对 startRecording(<0) 统一新建音轨，零原生改动。
  // 真实轨选中与 armed 互斥切换由同一次 selectedTrackId 赋值完成（单一真相源）
  onEmptySlotClick(): void {
    if (this.selectedTrackId === SELECT_NEW_TRACK) {
      this.selectedTrackId = SELECT_NONE;
      promptAction.showToast({ message: '已取消选中空轨位' });
    } else {
      this.selectedTrackId = SELECT_NEW_TRACK;
      promptAction.showToast({ message: '已选中空轨位：长按录音键将在新轨录音' });
    }
    // 覆盖"真轨选中 → armed"切换时原轨边框熄灭；真轨判定对 -2 天然不匹配
    this.syncSelectionFlags();
  }

  onCardLongPress(t: TrackVM): void {
    this.editTrackId = t.id;
    this.editName = t.name;
    this.editColor = t.color;
    this.editFx = t.fx;
    this.editDialogCtl.open();
  }

  onCardPan(t: TrackVM, offsetY: number): void {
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
        SymbolGlyph($r('sys.symbol.plus'))
          .fontSize(30)
          .fontColor([this.themeSubText])
        Text('空音轨').fontSize(12).fontColor(this.themeSubText)
        Text('点按选中空轨位').fontSize(10).fontColor(this.themeSubText)
          .margin({ top: 2 })
      }
      .width('100%').height('100%')
      .justifyContent(FlexAlign.Center)
      .border({
        // 空轨位幻影选中（selectedTrackId=-2）：虚线边框点亮为主题色 + 整卡提亮。
        // 直读 @State，V1 属性级更新（与 theme props 同机制），零节点重建
        width: 1.5,
        color: this.selectedTrackId === SELECT_NEW_TRACK ? this.themePrimary : this.themeSubText,
        radius: 16,
        style: BorderStyle.Dashed,
      })
      .opacity(this.selectedTrackId === SELECT_NEW_TRACK ? 1 : 0.55)
      .onClick(() => {
        this.onEmptySlotClick();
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
            // 循环水印（Symbol repeat 图标 + 文字）
            Row({ space: 3 }) {
              SymbolGlyph($r('sys.symbol.repeat'))
                .fontSize(20)
                .fontColor([argbToString(t.color)])
              Text('循环')
                .fontSize(24).fontWeight(FontWeight.Bold)
                .fontColor(argbToString(t.color))
            }
            .opacity(0.28)
          }
          if (t.recording) {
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
        // 宽度 0↔2 变化会让选中时卡片内容重排（观感"字变小"）；恒定宽度则零重排。
        // 选中/录音标记读 VM @Trace 字段：变化直通通知本卡片，不经 ForEach 重建
        width: 2,
        color: t.recording ? this.themeRecord :
          (t.selected ? this.themePrimary : Color.Transparent),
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

  // 引导图标：按住阶段麦克风，录音阶段录音圆点；switch 内字面量 $r 供编译期校验
  guideSymbol(): Resource {
    switch (this.guidePhase) {
      case GUIDE_RECORDING:
        return $r('sys.symbol.record_circle');
      default:
        return $r('sys.symbol.mic_fill');
    }
  }

  // 走带按钮上方气泡：按住阶段引导继续按住，进入录音后短时引导如何停止保存
  @Builder
  RecordGuidePopup() {
    Row({ space: 6 }) {
      SymbolGlyph(this.guideSymbol())
        .fontSize(14)
        .fontColor(['#FFFFFF'])
      Text(this.guidePhase === GUIDE_RECORDING ?
        '录音中 · 点按按钮停止并保存' : '继续按住 · 开始录音')
        .fontSize(12).fontWeight(FontWeight.Medium)
        .fontColor('#FFFFFF')
        .maxLines(1)
    }
    .padding({ left: 2, right: 2, top: 1, bottom: 1 })
  }

  @Builder
  TransportButton() {
    Stack({ alignContent: Alignment.Center }) {
      // 按住进度环：与 LongPressGesture 的 550ms 阈值同步走满，提供"还要按多久"的视觉指示
      if (this.guidePhase === GUIDE_HOLD) {
        Progress({ value: this.holdProgress * 100, total: 100, type: ProgressType.Ring })
          .width(94).height(94)
          .color(this.themeRecord)
          .backgroundColor('rgba(142,142,147,0.35)')
          .style({ strokeWidth: 4, enableSmoothEffect: false })
          .hitTestBehavior(HitTestMode.None)
      }
      Column() {
        if (this.playState === STATE_RECORDING) {
          SymbolGlyph($r('sys.symbol.stop_circle_fill'))
            .fontSize(32)
            .fontColor([this.themeRecord])
        } else if (this.playState === STATE_PLAYING) {
          SymbolGlyph($r('sys.symbol.pause_fill'))
            .fontSize(32)
            .fontColor(['#FFFFFF'])
        } else {
          SymbolGlyph($r('sys.symbol.play_fill'))
            .fontSize(32)
            .fontColor(['#FFFFFF'])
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
      .bindPopup(this.guidePhase !== GUIDE_NONE, {
        builder: this.RecordGuidePopup,
        placement: Placement.Top,
        popupColor: this.themeRecord,
        enableArrow: true,
        autoCancel: false,
        focusable: false,
        mask: false,
        radius: 18,
        backgroundBlurStyle: BlurStyle.NONE,
        targetSpace: 8,
      })
      .onTouch((event: TouchEvent) => {
        this.onTransportTouch(event);
      })
      .gesture(GestureGroup(GestureMode.Exclusive,
        LongPressGesture({ repeat: false, duration: HOLD_MS })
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
    .width(76).height(76)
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
        // 顶栏：三功能区（左=走带状态指示 / 中=当前音轨组 / 右=设置入口）。
        // 标题"多轨录音DAW"按需求移除；左右 layoutWeight(1) 对称撑开使组胶囊严格居中。
        // 图标统一用 HarmonyOS Symbol（SymbolGlyph），随主题换色
        // （docs/plan/实施中/图标Symbol库美化与顶栏三功能区重排方案.md）
        Row() {
          // ① 状态指示：图标+文字随 停止/播放/暂停/录音 切换
          Row({ space: 6 }) {
            SymbolGlyph(this.statusSymbol())
              .fontSize(16)
              .fontColor([this.statusColor()])
            Text(this.stateLabel())
              .fontSize(14).fontWeight(FontWeight.Medium)
              .fontColor(this.statusColor())
          }
          .layoutWeight(1)
          .justifyContent(FlexAlign.Start)

          // ② 当前音轨组胶囊
          Text(`组 ${this.groupIndex + 1}/${this.trackPages.length}`)
            .fontSize(12).fontColor(this.themeSubText)
            .padding({ left: 12, right: 12, top: 4, bottom: 4 })
            .borderRadius(999)
            .backgroundColor(this.themeCard)

          // ③ 设置入口（40×40 热区）
          Row() {
            SymbolGlyph($r('sys.symbol.gearshape'))
              .fontSize(22)
              .fontColor([this.themeText])
          }
          .layoutWeight(1)
          .justifyContent(FlexAlign.End)
          .onClick(() => {
            router.pushUrl({ url: 'pages/SettingsPage' });
          })
        }
        .width('100%')
        .padding({ left: 16, right: 12, top: 8, bottom: 8 })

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
                // 稳定身份 key：属性/选中/录音态不再拼入 key，由 VM @Trace 直通通知，
                // 卡片节点保持稳定不重建
                return `t${t.id}`;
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
            // 页 key 只含成员签名（轨 id 序列）：仅在轨增删/分页结构变化时页面重建。
            // 属性与选中/录音态全部走 VM @Trace 直通通知，不再拼入 key。
            // 历史注：旧写法 `page${pi}_${page.length}` 恒为 page0_4 曾致 UI 冻结在
            // 首次快照，上一轮改拼全量内容签名强制整页重建修复 —— 二者均已被
            // V2 观测方案（TrackVM + 稳定 key）取代，正确性与更新粒度兼得。
            const ids: string = page.map((t: TrackSlot) => {
              return t === null ? 'e' : `${t.id}`;
            }).join('_');
            return `page${pi}_${ids}`;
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
            SymbolGlyph($r('sys.symbol.backward_end_fill'))
              .fontSize(26)
              .fontColor([this.themeText])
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
            // 节拍器：开=music_fill 主题色，关=music 次要色（形状+颜色双信号）
            SymbolGlyph(this.metronomeOn ? $r('sys.symbol.music_fill') : $r('sys.symbol.music'))
              .fontSize(26)
              .fontColor([this.metronomeOn ? this.themePrimary : this.themeSubText])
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

  // 走带状态 → Symbol 图标/颜色（顶栏状态指示用）。switch 内字面量 $r，编译期可校验符号名
  statusSymbol(): Resource {
    switch (this.playState) {
      case STATE_PLAYING:
        return $r('sys.symbol.play_fill');
      case STATE_RECORDING:
        return $r('sys.symbol.record_circle');
      case STATE_PAUSED:
        return $r('sys.symbol.pause_fill');
      default:
        return $r('sys.symbol.stop_circle');
    }
  }

  statusColor(): string {
    if (this.playState === STATE_RECORDING) {
      return this.themeRecord;
    }
    if (this.playState === STATE_PLAYING || this.playState === STATE_PAUSED) {
      return this.themePrimary;
    }
    return this.themeSubText;
  }
}
