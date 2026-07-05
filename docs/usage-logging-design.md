# 使用数据记录策略(按键 + 时间 → 家长多维统计)

> 2026-06-20 · 待 siyang 评审 · 跨所有模式(完整/逐个/游戏)· **建议现在就先做、独立于游戏**

## 目标

记录**所有按键操作 + 时间**,格式利于统计,家长后续可**各维度查询**。原则:**先把数据收全,统计方式后续再优化**(所以格式要 schema-灵活,能随时加维度)。两个下游用途:
1. 家长查:每个字母练了多少、准不准、反应快慢、进步曲线、爱按哪些键、薄弱在哪、玩了多久。
2. 喂**自适应选字母**(游戏 §3):熟悉里插不熟悉、错多了从附近熟悉的起、统计高频键等。

## 格式:JSONL(每行一个事件的 JSON),追加写,存 SD

**为什么 JSONL 而不是 CSV**:
- **追加式、崩溃安全**:每个事件写一行 + flush;娃随时断电也只丢最后一行。
- **schema 灵活**:以后加维度(新字段)不破坏旧数据——直接满足"统计方式后续优化"。CSV 列一旦定死,加维度要迁移。
- **任何工具都能读**:Python/pandas、jq、未来的 app。需要 CSV 随时能从 JSONL 导出(反过来不行,JSONL 是超集)。

> **SD 命名空间(2026-06-20)**:本应用新增数据统一收进 `/cardputer-abc/`(常量 `APP_DIR`,改名只改一行),不污染卡根、跟别的固件分得清:
> ```
> SD 根/
> ├── <app>-ADV.bin        ← app bin(launcher 要求在根)
> ├── audio/               ← 数字播放器(沿用根,不动)
> ├── packs/               ← 内容包(兼容:有 /cardputer-abc/packs 则优先,否则用根)
> └── cardputer-abc/
>     ├── log.jsonl        ← 使用日志(追加,>~2MB 滚 log-<boot>.jsonl)
>     └── wifi.txt         ← 可选 WiFi 预置(主存 NVS;兼容根 /wifi.txt)
> ```
> 家长**插 USB 走 U盘模式**把 `cardputer-abc/log.jsonl` 拉走查。

## 事件 schema(核心字段每条都有 + 事件专属)

核心(每条):
```
boot  开机计数(NVS,每次上电 ++)
ms    millis() 自本次开机
sess  会话号(每次进某模式/开一局 ++)
ev    事件类型
mode  full | step | game | menu
```
事件专属(示例):
```jsonl
{"boot":7,"ms":1200,"sess":3,"ev":"session","mode":"game","lvl":1,"skin":"mole","pack":"us-kid","wall":1718900000}
{"boot":7,"ms":1500,"sess":3,"ev":"target","mode":"game","tgt":"A"}
{"boot":7,"ms":4400,"sess":3,"ev":"press","mode":"game","key":"B","tgt":"A","ok":0,"rt":2900}
{"boot":7,"ms":4600,"sess":3,"ev":"hint","mode":"game","tgt":"A","kind":"pos","say":"A 在你左边"}
{"boot":7,"ms":7300,"sess":3,"ev":"press","mode":"game","key":"A","tgt":"A","ok":1,"rt":5800}
{"boot":7,"ms":7400,"sess":3,"ev":"reward","mode":"game","tgt":"A","streak":3}
{"boot":7,"ms":9000,"sess":3,"ev":"press","mode":"step","key":"M"}   // 探索模式也记(统计"听了啥")
```
- `ok` 对/错、`rt` 从出题到按下的反应毫秒数(教育上最值钱的指标之一)。
- **所有键都记**(字母/音量/方向/设置/ding 键),带 `key`;统计时再过滤。"数据全"。

## 时间策略(2026-06-20 定)⚠️

**硬件事实(已查证)**:Adv **无独立 RTC 芯片**(5 个真·ADV 固件 grep 不到 BM8563/PCF8563 类驱动,只有 ESP32-S3 内部 RTC)。内部 RTC **深睡+电池能保,真断电就丢(归零≈1970)**。所以**按"关机后可能丢时间"设计**。

**三件套**:
1. **`ms` 永远记**(+ `boot`+`sess`):全序 + 相对时间(反应时/序列/时长),**零依赖时钟**,真源。
2. **anchor 事件**:NTP 一同步就写一条 `{"ev":"clock","ms":<now>,"wall":<epoch>,"src":"ntp"}`。**同一次开机内**任何事件 E 可反算:`wall(E)=wall_anchor+(E.ms−ms_anchor)` → **同步前的数据也能准确回填墙钟**。边界:仅同一次开机有效;某次开机全程没联网→无 anchor→那次只剩相对时间(无持久 RTC,回填不了)。
3. **冗余盖 `wall` + 阈值守卫**:时间**有效时**每条事件额外盖 `wall`(行自包含,分析省事)。**有效判据**:`now ≥ WALL_MIN` 才算真,否则不盖、不写 anchor。`WALL_MIN` = **固件编译日期**(最稳,合法时间不可能早于固件诞生)或 `1704067200`(2024-01-01)。未同步时 `time()` ≈ 1970+开机秒数(小数字),阈值正好挡掉脏数据。

> 教育最值钱的反应时/进步序列**不需要墙钟**;墙钟靠 NTP(Adv 有 WiFi)+ anchor 尽量补,补不上就只用相对时间,不污染。

## 写入策略(性能/磨损)

- 每事件**追加一行 + flush**(安全,断电最多丢一行)。一行很短,音频走另一条路,基本不卡。
- 若娃狂按导致音频打嗝 → 退化为"RAM 缓冲几条 + 定时 flush + 断电钩子 flush"。先简单,有问题再说。

## 落地:埋点位置

- **一个 `logEvent(...)` 函数**,在 `handleKeys` 最底层埋每次按键;在游戏状态机埋 target/press/ok/hint/reward;进模式埋 session。
- **现在就能先做的最小版**:完整/逐个模式里每次字母键 → 记一条 `press`。数据立刻开始攒,等游戏的自适应选字母上线就有历史可用(= 你说的"统计听的现在就能做")。

## 家长查询(companion)

- `tools/stats.py`:读 JSONL → 输出 ① 每字母:次数/准确率/平均反应时/跨会话趋势 ② 每会话:时长/题数/准确率 ③ 高频键 ④ 薄弱字母(准确率低/反应慢)。
- 家长流程:**U盘模式拉 `/cardputer-abc/log.jsonl` → 跑 stats.py**。未来可升级成网页 dashboard。**数据全是前提,统计随后优化。**

## 与游戏的接口(选字母封装)

```
char pickTarget(ctx)   // ctx 能读到 stats/history
  MVP:   pickRandom()
  后续:  pickAdaptive() —— 熟悉里插生疏 / 错多从附近熟悉起 / 间隔重复 / 高频优先
```
选字母策略**插件化**,换实现不动游戏循环;它吃的就是本文件记的数据。

## 实现状态(2026-06-20)

- ✅ **P0 已实现**(固件 + `tools/stats.py`,commit 见 git):`logWrite()`/`logKey()` 埋进 `handleKeys` 最底层,记**所有按键**(word 字符 + enter/del/fn),带 `boot`(NVS 计数)/`ms`/`mode`;开机记一条 `session`。JSONL 追加写 `/cardputer-abc/log.jsonl` 每条 flush。编译 1.07MB/81% flash。**先只相对时间**。
- ✅ **NTP 墙钟层 = 已实现**(2026-06-20,先以为要延期、后纠正):`pollNtp()` 非阻塞——SD 有 `/wifi.txt`(第1行SSID/第2行密码)才连,连上 configTime,时间 ≥ WALL_MIN 即写 anchor + 之后盖 `wall`,**同步完断网省电**;无 `/wifi.txt` = 零动作只相对时间。
  - **踩坑+纠错**:初版默认分区 1.2MB app,加 WiFi 库报 `text exceeds available space`。一度误判"扩分区会破 launcher 兼容"——**错的**:① 板子有 `PartitionScheme=huge_app`(3MB app)等现成方案;② launcher 装 app 是抽 app 进自己的槽,**Bruce(~3MB 带 WiFi)都能被 launcher 装** → 槽足够大。改用 `huge_app` 编译,WiFi 版 **1.64MB/52%**,装得下、也照样进 launcher。
  - FQBN 加 `PartitionScheme=huge_app`(完整:`PSRAM=disabled,PartitionScheme=huge_app,USBMode=default,UploadMode=cdc`)。
- ✅ **设备上配 WiFi(成品化,2026-06-20)**:设置菜单加两行——
  - **「WiFi」**:Enter 进列表子屏 `[+ 添加]` + 已存网络;添加走**屏上键盘输入** SSID/密码,**存 NVS(掉电不丢,不靠 SD 文件)**,可存多个(WIFI_MAX=6),选中某网络 Enter 删除。开机优先读 NVS,`/wifi.txt` 仍可选作批量预置/导入。多网络 `pollNtp` 逐个 8s 非阻塞试连,谁在连谁。
  - **「时间同步」**:值列显状态(已同步则显 `MM-DD HH:MM` 本地时间 / `未配` / `同步中` / `未同步`),Enter **手动发起同步**。configTime 用东八区(显示本地),存的 `wall` 仍是 UTC epoch。
  - **隐私**:输 WiFi 名/密码时(`pickKind==5`)**不记按键日志**,防密码明文落 SD。
- 待办:游戏状态机里补 target/press(ok/rt)/hint/reward 埋点(随游戏 P1 做);自适应 `pickTarget`(吃已攒数据)。
