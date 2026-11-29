// TrackVM.ets — 音轨 UI 视图模型（状态管理 V2 观测类）
// @Trace 字段变化直通通知读取它的 UI，不依赖父组件重建；配合稳定 ForEach key
// （`t${id}`），属性变化只刷新受影响的卡片区域，整页不再销毁重建。
// 历史背景：TrackInfo 是 NAPI 返回的普通 interface，V1 @State 数组无逐项观测能力，
// 上一轮只能把易变状态拼进 ForEach key 强制整页重建（修冻结 bug 的权衡），
// 本类用 V2 观测取代该机制（docs/plan/实施中/音轨Mute-Solo互斥与选中延迟优化方案.md）。
import { TrackInfo, FxSettings } from 'libdaw_engine.so';
import { defaultFxSettings } from './Types';

@ObservedV2
export class TrackVM {
  readonly id: number;
  @Trace name: string = '';
  @Trace color: number = 0xFF3D6AFF;
  @Trace mute: boolean = false;
  @Trace solo: boolean = false;
  @Trace loop: boolean = false;
  @Trace durationSec: number = 0;
  // fx 供编辑弹窗打开时读取快照（弹窗内部整体重建 editFx），无需观测
  fx: FxSettings = defaultFxSettings();
  // 选中/录音中标记：由页面在 selectedTrackId/recordingTrackId 变化时镜像同步
  //（二者仍是页面逻辑真相源；VM 字段只承担渲染直通）
  @Trace selected: boolean = false;
  @Trace recording: boolean = false;

  constructor(id: number) {
    this.id = id;
  }

  // 就地更新字段（不换对象引用）：@Trace 字段仅在值变化时通知对应 UI
  syncFrom(t: TrackInfo): void {
    this.name = t.name;
    this.color = t.color;
    this.mute = t.mute;
    this.solo = t.solo;
    this.loop = t.loop;
    this.durationSec = t.durationSec;
    this.fx = t.fx;
  }
}
