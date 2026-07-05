# 方案:Launcher 兼容 / U盘 / PSRAM 校正

> 2026-06-19 · 待 siyang 评审决策 · 背景:历史上"launcher 跑不起来"真因是 PSRAM(已查证),非"太大"

## 0. 先厘清三件不同的事

| 轴 | 是什么 | 现状 |
|---|---|---|
| **PSRAM** | 板子有没有 / 编译开不开 | ✅ **已定论+校正(2026-06-19)**:此板**无 PSRAM**(`ESP32-S3FN8` 命名无 R 后缀 + 实测 `chip is not connected` + 官方页只列 8MB flash 三重证实;网搜 AI 摘要那句"有 PSRAM"是把 flash 当 PSRAM 的误读)。FQBN 已从误用的 `PSRAM=opi` 改为 `PSRAM=disabled`,design.md 矛盾处全部清掉 |
| **USB 模式** | `hwcdc`(默认,launcher/自动刷机友好)↔ `default`(TinyUSB,U盘 MSC 必需) | 固件用 `USBMode=default` 换来 U盘功能,代价=刷机要 1200bps-touch、launcher 下 USB 会打架 |
| **烧录方式** | 永久烧 merged.bin(0x0,覆盖 launcher,开机直进 ABC)↔ launcher 从 SD 临时加载 app bin(~1.1MB,不覆盖,重启回 launcher) | 当前走永久烧;launcher 路当年被 PSRAM 卡死,**现在 PSRAM 障碍已消** |

**关键事实:当年的 launcher 拦路虎(PSRAM)没了**;现在挡 launcher 的只剩 USB 模式(TinyUSB)这一条,且只影响 U盘那块,不影响音频/屏幕/键盘。

## 1. 核心取舍(一个开关,二选一,无法兼得)

`USBMode` 是单刀:
- `default`(TinyUSB)→ **有 U盘(免拔卡传包)**,但刷机要 cdc-touch、launcher 下 USB 抽风
- `hwcdc`(默认)→ **launcher 友好 + 原生自动刷机**,但**没有 U盘**

## 2. 三个方案

### 🅐 维持现状(TinyUSB + U盘),只走永久烧录,放弃 launcher
- 理由:成品是给 3 岁娃的,**最终必然永久烧**(开机直进 ABC、无菜单);launcher 对成品无意义;U盘 是真有用的便利(更新内容包免拔卡)。
- 测试也用永久烧(已验证,cdc 免按键)。
- **改动**:仅做第 3 节 PSRAM 校正。零新构建。
- 适合:你不真需要 launcher,U盘 便利 > launcher。

### 🅑 双构建 profile(推荐,如果你要 launcher)
- `app`(产品/默认):`USBMode=default` + U盘,永久烧。真正的玩具。
- `launcher`(测试 / 多 app 用户):`USBMode=hwcdc`、`#ifdef` 掉 U盘代码,出 launcher 可加载的 app bin。
- **改动**:加一个编译宏(如 `ABC_LAUNCHER_BUILD`)门控 U盘/USB 代码 + 一个 build 脚本一次出两份 bin + PSRAM 校正。
- 适合:你想 ① 用 launcher 测试又不覆盖现有设置,或 ② GitHub release 同时给 launcher 用户一份。

### 🅒 单构建纯 launcher 友好(砍掉 U盘)
- 全程 `USBMode=hwcdc`、无 U盘。launcher 可加载 + 刷机最省事。
- 代价:丢 U盘(更新包得拔卡)。
- 适合:launcher 兼容 > U盘,且不介意拔卡。

## 3. PSRAM / FQBN 校正 — ✅ 已完成(2026-06-19,文档部分)

1. ✅ 编译 FQBN:`PSRAM=opi` → **`PSRAM=disabled`**(launcher app bin 已用此重编)。
2. ✅ design.md:line 41/56-57/64 + 加载方式行 的 opi / "8MB PSRAM" / "载入 PSRAM" 错误说法全部清掉。
3. ✅ m5burner.md / README:核查,本就写"无 PSRAM"、FQBN 不含 opi,无需改。
4. ⬜ **重刷设备**:设备现仍跑早先 `PSRAM=opi` 版(能跑只是脏),待重刷 `disabled` 正式版收尾。

## 4. Launcher 实测机制(若走 🅑/🅒)

- launcher(bmorcelli "Launcher",扫 SD 根目录 `.bin`)加载的是 **app bin(~1.1MB),不是 merged.bin(4MB)**。
- SD 准备:`cardputer-abc.bin` 放卡根 + 内容包放 `/packs/`。开机 → Launcher → SD 菜单 → 选 `cardputer-abc` 临时运行。
- **不覆盖 launcher**;**返回 = 重启/断电**(没集成 SD-Updater 软返回钩子)。
- launcher 下 **U盘不工作**(hwcdc 构建本就没 U盘)。

## 5. 我的建议

- 默认 **🅐**:成品反正永久烧,U盘 是真便利,launcher 对玩具无意义 —— 最省事。
- 但你反复问 launcher,若你想"用 launcher 测试不覆盖设置"或"release 给 launcher 用户一份" → 走 **🅑**(中等复杂度,鱼和熊掌兼得)。
- **🅒** 仅当你判定 launcher 兼容比 U盘 重要。

**第 3 节 PSRAM 校正无论选哪个都先做。** 等你定 🅐/🅑/🅒,我再动手。

## 决策点(你来填)

- [ ] 选 🅐 / 🅑 / 🅒
- [ ] PSRAM 校正现在就做?(独立、低风险,建议 ✅)
- [ ] 若 🅑/🅑:要不要顺带给 launcher 构建加"软返回菜单"(集成 M5Stack-SD-Updater 的返回钩子,玩完不用断电)?
