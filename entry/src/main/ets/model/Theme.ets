// Theme.ets — 颜色主题定义（设置页切换，AppStorage 全局生效）

export interface ThemeColors {
  name: string;
  bg: string;
  card: string;
  primary: string;
  text: string;
  subText: string;
  record: string;
}

export const THEMES: ThemeColors[] = [
  {
    name: '深空黑',
    bg: '#101014',
    card: '#1C1C22',
    primary: '#3D6AFF',
    text: '#F2F2F7',
    subText: '#8E8E93',
    record: '#FF3B30',
  },
  {
    name: '暗夜紫',
    bg: '#14101F',
    card: '#201A31',
    primary: '#AF52FF',
    text: '#F5F2FA',
    subText: '#9A8EB0',
    record: '#FF4D6D',
  },
  {
    name: '森林绿',
    bg: '#0E1613',
    card: '#182420',
    primary: '#34C759',
    text: '#EFF5F0',
    subText: '#8FA598',
    record: '#FF5722',
  },
  {
    name: '晨雾白',
    bg: '#F4F5F7',
    card: '#FFFFFF',
    primary: '#2456E6',
    text: '#1A1A1E',
    subText: '#7C7C82',
    record: '#E03A2F',
  },
];

export function applyTheme(index: number): void {
  const i: number = Math.max(0, Math.min(THEMES.length - 1, index));
  const t: ThemeColors = THEMES[i];
  AppStorage.setOrCreate('themeBg', t.bg);
  AppStorage.setOrCreate('themeCard', t.card);
  AppStorage.setOrCreate('themePrimary', t.primary);
  AppStorage.setOrCreate('themeText', t.text);
  AppStorage.setOrCreate('themeSubText', t.subText);
  AppStorage.setOrCreate('themeRecord', t.record);
  AppStorage.setOrCreate('themeIndex', i);
}
