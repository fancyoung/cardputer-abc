# 游戏模式 v2:出题轴 × 呈现皮 架构设计

> 2026-07-08 · Fable 设计,交 Opus 实施 · 前置阅读:[game-mode-design.md](game-mode-design.md)(v1 框架,"轴 × 皮"原则在 §0/§9)
> 现状:游戏只有一种出题(显字母+念名),皮(GT_MOLE/GT_GUN/GT_DRIVE)只换配色和标签文字。
> 本文把两根轴真正做成可扩展的:**出题配方表驱动** + **呈现皮资产化**,判定内核零改动。

---

## 0. 一图看全

```
            ┌─ 出题配方 PromptRecipe(给什么提示)──表驱动,加一行=加一个模式
玩法 = 核心循环 ×
            └─ 呈现皮 Theme(长什么样/什么音效)──SD 资产目录约定,换文件=换皮

核心循环(不动):出题 → 等按键 → 判定 → 反馈(零惩罚)→ 下一题
```

两轴正交:任何出题配方 × 任何皮 都能组合。打地鼠不是一个"关",是套在任意配方上的皮。

---

## 1. 轴一:出题配方(PromptRecipe)

### 1.1 配方表

每个配方 = 3 个件:视觉给不给字母 × 视觉给不给单词图 × 音频念什么。**表驱动,新模式=加一行**:

```cpp
enum GAud : uint8_t { GA_NAME, GA_WORD };            // 音频件:字母名 / 单词
struct PromptRecipe {
  bool showLetter;   // 屏上显大字母?
  bool showImg;      // 屏上显单词图?
  GAud aud;          // 出题念什么
  const char *en, *zh;
};
static const PromptRecipe GPROMPTS[] = {
  { true,  false, GA_NAME, "See+Hear",   "看字母听音" },   // GP0 = 现状(默认)
  { false, false, GA_NAME, "Hear only",  "只听字母音" },   // GP1 去视觉拐杖
  { true,  true,  GA_NAME, "Letter+Pic", "字母音+配图" },  // GP2 字母+念名+单词图(过渡档)
  { false, true,  GA_WORD, "Word+Pic",   "单词音+配图" },  // GP3 念"apple"+苹果图→按 A
  { false, false, GA_WORD, "Word only",  "只听单词音" },   // GP4 最难:纯听词找首字母
};
static const uint8_t GP_COUNT = sizeof(GPROMPTS) / sizeof(GPROMPTS[0]);
uint8_t gamePrompt_ = 0;   // NVS "gprompt"
```

对应 v1 的难度阶梯:GP0=L1、GP1=L2、GP3≈L3。L4/L5(拼写/补缺)是**序列判定**,不进这张表,留 v3。

### 1.2 音频原子映射

| 音频件 | 路径 | 备注 |
|---|---|---|
| GA_NAME | `<pack>/<L>/10-name.wav` | 现有 `gameSay()` 即此 |
| GA_WORD | `<pack>/<L>/{30,40,50}-word<n>.wav` | n∈1..3 每题随机,probe 存在性,缺则降到 word1,再缺降 GA_NAME |

把 `gameSay(char)` 泛化出 `gamePlayAtom(String path)`(内部逻辑同现在:关旧流→openWavStream);`gameSay` 保留原签名调用它。**错后念错键名、自动重念,永远用 10-name**(教学语义不变)。

- 重念(reprompt)念的 = 出题音本身(GA_WORD 模式重念单词),但错后的方向提示语义仍围绕首字母。
- `60-isfor.wav`("A is for apple...")句式模式先不进表——它一句 3 个词,和"按首字母"的映射对 3 岁模糊。留待拍。

### 1.3 视觉件:单词图

- 图 = 既有翻页帧体系:`<pack>/<L>/<style>/w<n>m00.jpg`(该词 motion 第 0 帧、全屏 240×135,`flipTick` 同款素材)。
- **音图同源契约**:`tools/make_tts.py` 与 `tools/make_anim.py` 都 `from fetch_images import WORDS`——`30-word1.wav` 的词和 `w1*.jpg` 的图**天然同一个词**。这是本设计成立的前提,写死进文档:**改词表只许改 `tools/fetch_images.py` 一处**。
- 出题时静止显示 `w<n>m00.jpg` 一帧即可(事件驱动、不轮播,省电;想要动留 v3)。

### 1.4 能力探测与跨包回退(关键设计)

现实:`us-teach`/`gb-teach` 有单词音**无图**;`us-kid` 有图**无原子音**(只有整段歌)。所以:

```
gameAssetProbe()   // gameStart() 和切包后各跑一次,结果缓存
  gCanWord   = SD.exists(<curPack>/A/30-word1.wav)      // 单词音能力
  gImgPack   = 当前包有 A/<style>/w1m00.jpg ? 当前包
             : 遍历 packDirs 找第一个有的(实际=us-kid)
             : ""                                        // 图能力
```

- **音频永不跨包**(音色一致性:别让教学腔和童声歌混在一个游戏里);**图片可跨包**(图无音色问题)。
- 配方可用性:GP1 恒可用;GP3/GP4 需 `gCanWord`;GP2/GP3 需 `gImgPack != ""`。
- 设置里 ◀▶ 循环**跳过不可用配方**;NVS 存的配方失效(换卡/换包)→ 静默回退 GP0。
- 跨包取图路径:`packsBase + "/" + gImgPack + "/" + L + "/" + imgStyle + "/w" + n + "m00.jpg"`(imgStyle 沿用全局画风设置;该 style 缺则试另一 style)。

### 1.5 脚手架(字母隐藏模式的零失败保障)

GP1/GP3/GP4 不显字母,但 3 岁不能卡死:

1. 按错 → 现有方向提示 `<<<  A ?` **本来就带目标字母**,保持——这就是第一级揭示。
2. 自动重念第 2 次起(即 `gameReprompts >= 1` 再触发时)→ 运行时置 `gameReveal = true`,gameDraw 把大字母画出来(等效临时降为 GP0 视觉)。下一题重置。
   - 现 `GAME_REPROMPT_MAX = 1`(防无人时报字母)。改为:**上限仍是安静,但在第 1 次重念的同时就 reveal**——即"再念一遍时把答案亮出来",之后安静交给熄屏。不增加播报次数,不破坏 b407e45 的省电修复。

---

## 2. 轴二:呈现皮(Theme)资产化

### 2.1 皮 = 配色 + 三个 hook 点 + 一个资产目录

hook 点就三个,全部对应现有函数里的固定位置:

| hook | 现状 | v2 |
|---|---|---|
| 出题时(prompt) | 无音效,画配色底 | 可选 pop 音效 + 可选 wait 帧 |
| 答对时(reward) | 共享 congrats 池 + "* * YAY * *" | 皮专属 hit 音效池 + hit 动画帧(锤打地鼠) |
| 答错时(miss) | 共享 wrong 池 + 方向提示 | 皮专属 miss 音效池(可无) |

### 2.2 SD 目录约定(零代码换皮的延续)

```
packs/_game/
  congrats-1..3.wav  wrong-1..2.wav      # 既有共享池,继续作为兜底
  themes/
    mole/
      theme.txt                          # 可选:fps=8 / bg=0x0260 / accent=green
      pop-1..N.wav                       # 地鼠冒头"啵"(可无)
      hit-1..N.wav                       # 锤打"咚!"+ 欢呼(可无)
      miss-1..N.wav                      # 软"哎呀"(可无)
      wait00.jpg                         # 出题静止帧:地鼠举牌冒头(可无)
      hit00..hit03.jpg                   # 答对动画:锤落→地鼠被砸扁眯眼(可无)
    gun/   ...同构,内容后置
    drive/ ...同构,内容后置
```

- `_game` 以 `_` 开头,`scanPacks`/兜底扫描(ino 约 432 行 `n[0] != '_'`)天然跳过,themes 放这里不会被当内容包,安全。
- **三级兜底**(与 ding/congrats 既有模式同构,皮永不因缺资产而坏):
  皮目录音效 → 共享池(congrats/wrong)→ 代码合成音(琶音/双音)。
  帧同理:hit 帧 → 没有就画现状的 "* * YAY * *" 文案。**即:一个空的 themes/mole/ 目录 = 现在的效果**,资产是纯增量。
- 音效池按文件名探测数量(启动 probe 一次缓存 N,随机取),换 wav 即调音,不改码——延续 §9.4 决策。

### 2.3 帧规格与绘制约束

- 全屏 240×135 jpg,`drawJpgFile` 直画(flipTick 同款路径,无 PSRAM 也 OK,**不新增大 sprite**)。
- **构图契约**:帧的主体(地鼠/枪靶)画在**下半区 y≥72**;上半区留给大字母(锚点 120,50)和顶栏(皮名/连对)。字母和提示行由固件叠画(drawString 直接压在 jpg 上,现有顶栏做法)。
- 配方含单词图时(GP2/GP3):**单词图优先占屏**,皮只出音效不出帧(两张全屏图打架没意义)。规则一句话:`有 wordImg 就画 wordImg,否则画皮的帧,否则画配色底`。
- 动画只在 reward 期间跑:`gameTick` 里按 `frameMs` 步进 hit00..hitNN(gameTimer 现有 1600ms 窗口,4 帧 @8fps 用 500ms,富余)。**wait 帧是静止一帧**,不循环——保持事件驱动省电(display-flicker 文档的原则)。

### 2.4 描述符(代码侧)

```cpp
struct GThemeDef { const char* dir; uint16_t bg, accent; const char *en, *zh; };
static const GThemeDef GTHEMES[] = {
  { "mole",  0x0260, TFT_GREEN, "Mole",  "打地鼠" },
  { "gun",   0x000C, TFT_RED,   "Shoot", "打枪" },
  { "drive", 0x2945, TFT_CYAN,  "Drive", "开车" },
};
// probe 结果缓存:每皮 {nPop, nHit, nMiss, nHitFrames, hasWait}
```

现有 `GT_MOLE/GT_GUN/GT_DRIVE` 枚举、NVS "gtheme"、游戏内 ◀▶ 切皮(gameKey 里 `,` `/`)全部保留,只是 gameDraw/gameCongrats/gameWrongCue 里的 switch 改为查表+资产探测。

### 2.5 mole 皮资产怎么做(内容管线)

- **音效先行,图后补**——皮是分层交付的,只有 hit-*.wav(打击"咚!"+短欢呼)就已经"换了打地鼠音效"(你要的第一步)。做法同 `_game` 现有池:合成打击音(低频 thump + 木鱼质感)或 TTS/现成 CC0 采样,`build/sd-ready/packs/_game/themes/mole/` 直接放文件。
- 帧走既有像素管线:新脚本 `tools/make_game_theme.py`,复用 `make_anim.py` 的 OpenMoji→像素化+hue-shift 描边经验(memory 里踩过十几轮的那套)。素材:OpenMoji 地鼠/仓鼠 + 🔨,合成"冒头举牌"“锤落砸扁"序列,底色烘焙成皮的 bg(jpg 无 alpha,帧自带背景,构图按 §2.3 契约)。
- gun/drive 皮:目录约定已就位,内容完全后置,零代码。

---

## 3. 固件改动面(给 Opus 的精确锚点)

基于 `firmware/cardputer_abc/cardputer_abc.ino`(2173 行,行号为 2026-07-08 快照,以函数名为准):

| # | 位置 | 改什么 |
|---|---|---|
| 1 | 全局区 ~137-152 | 加 `GPROMPTS[]` 表、`gamePrompt_`、`gameWordIdx`、`gameReveal`、asset probe 缓存变量;`GThemeDef` 表 |
| 2 | `gameSay()` ~1637 | 泛化出 `gamePlayAtom(path)`;新增 `gameSayPrompt()` 按配方选原子(词模式先 probe 30/40/50 存在) |
| 3 | `gameCongrats()` ~1647 / `gameWrongCue()` ~1658 | 改三级兜底:皮池 → 共享池 → 合成音;新增 `gamePopCue()` |
| 4 | `gameDraw()` ~1668 | 重构为组合式:底(wordImg > 皮wait帧 > 配色) + 字母(showLetter‖gameReveal) + 顶栏 + 状态层(reward帧/方向提示)。**顶栏/提示行文字必须最后画**(压在 jpg 上) |
| 5 | `gamePrompt()` ~1704 | 选词号+resolve 图路径、`gameReveal=false`、播 pop 音效(有则先 pop 后念?**不:pop 与念题叠放会打断流——pop 只在无语音间隙插,P3 再调,先不做 pop**) |
| 6 | `gameNext()` ~1713 | 不变 |
| 7 | `gameReward()` ~1720 | 起 hit 帧动画(记 frame 起点),音效走新兜底链 |
| 8 | `gameTick()` ~1763 | reward 分支里加帧步进;reprompt 分支里同时置 `gameReveal=true` + 重画(§1.5) |
| 9 | `gameStart()` ~1728 | 调 `gameAssetProbe()`(含皮资产探测);校验 NVS gprompt 可用性,失效回 GP0 |
| 10 | 设置菜单 `drawSettings()` ~1475 / `changeRow()` ~1530 | `SET_ROWS` 14→15;labels/values 在「模式」(index 4)后插「游戏出题」;**⚠️ changeRow 的 case 序号与 labels 顺序强耦合,5 之后全部 +1**,恢复默认 case 里加 `gamePrompt_=0; prefs.putUChar("gprompt",0);` |
| 11 | 日志 `gameKey()` ~1736 | game 事件加字段:`"m":gamePrompt_,"th":gameTheme,"w":gameWordIdx`(ok 和 miss 都加) |
| 12 | `loadSettings`/setup 读 NVS | 读 "gprompt"(默认 0) |

不碰:完整/逐个模式、数字播放器、电源管理、按键派发主干。

**验收红线**(沿用发版前审查经验):
- 空 SD/缺 `_game`/缺 themes 目录:游戏必须照常可玩(全兜底路径过一遍)。
- us-kid 当前包 + GP3:图来自本包、词音不可用→GP3 应被跳过(us-kid 无 30-word1)。us-teach 当前包 + GP3:音来自本包、图跨包来自 us-kid。两个组合都要真机验。
- 恢复默认后 gprompt 归零;换包后失效配方静默回退不弹错。
- 低电横幅在新 gameDraw 各分支仍可见(`drawLowBattBanner` 保持在最后)。

---

## 4. 分期实施(每期可编译可玩,单独 commit)

| 期 | 交付 | 新资产 | 说明 |
|---|---|---|---|
| ~~**V2-P1 出题轴**~~ ✅ 2026-07-08 | 配方表 + 设置行 + GP1/GP4 + 能力探测 + scaffold reveal + 日志字段 | **零** | 已实现并编译过(53% flash)。见文末「P1 实现记录」 |
| ~~**V2-P2 图模式**~~ ✅ 2026-07-08 | 跨包图 resolver + GP2/GP3 | 零 | us-kid 的 w*m00.jpg 现成。见文末「P2 实现记录」 |
| **V2-P3 皮资产化** | themes 目录约定 + 三级兜底 + mole hit/miss 音效 | mole 音效 wav ×3-5 | 到这步"切打地鼠=换音效"达成 |
| **V2-P4 皮动画** | reward 帧动画 + mole 帧 + `tools/make_game_theme.py` | mole 帧 jpg ×5-6 | 锤打地鼠可视化 |
| 后续 | gun/drive 皮内容、isfor 句式、计时轴、自适应选字母(吃日志) | — | 见 v1 §7 P3-P5 |

## 5. 已定默认 & 待拍

**已定**(本文档拍板,与 v1 §9 决策一致方向):
- 默认配方 GP0、默认皮 mole;游戏内 ◀▶ 只切皮,**配方只在设置里改**(难度=家长决策,防娃乱按换难度)。
- 音频不跨包、图片跨包;三级兜底;wait 帧不循环。
- pop 音效 P3 前不做(与念题叠放问题)。

**待拍**(不阻塞 P1/P2):
- [ ] GP2 要不要显字母(本文档定为**显**,作过渡档;若嫌档位多可砍掉 GP2)。
- [ ] mole 形象选型:OpenMoji 像素化 vs 手绘(参考 ambulance 手绘先例)。
- [ ] 词模式下"错 3 次直接下一题"是否该成为默认(v1 §10 遗留,现默认仍=等按对)。
- [ ] **打错时的语音反馈**(2026-07-19 暂关,待重想):
  - **现状**:打错**不朗读任何东西**,只留软"哎呀"+方向提示。原来会念"你按到的键名"(把错误变顺带认字),已注释掉(`gameKey` 里 `// gamePendingSay = up;`),`gameTick` 播放逻辑保留,取消注释即恢复。
  - **为什么关**:siyang 觉得"念错键名"这套先隐藏,后续再想清楚要不要。
  - **曾提但未做的完整引导语**「You pressed B, now press A」(全英文,匹配 pack 的 en-US-JennyNeural 音色,避免中英混音撕裂):**若将来要做,"now press X"(念出目标)必须跟视觉亮字母走同一个 `GAME_REVEAL_MISSES` 门槛**——否则在"只听单词音"(GP4)档,每次打错都把拼读答案(首字母)念出来,架空 GP4 要练的技能;而"You pressed X"半句任何时候可念(点名错键不泄答案)。需 2 个连接短句音(`you-pressed`/`now-press`)进 `_game/` 池 + 固件把单段待念改成小的音频序列队列。

---

## 6. P1 实现记录(2026-07-08)

已落地并编译过(`arduino-cli` FQBN 同 README,flash 53%)。改动全在 `firmware/cardputer_abc/cardputer_abc.ino`:

- **配方表**:`enum GAud` + `struct PromptRecipe` + `GPROMPTS[5]` + `GP_COUNT`;`gPromptOk(i)` 判可用性。⚠️ `gPromptOk` **函数定义必须放在 FaceExpr 枚举之后**(game 区),否则 Arduino 把自动原型插到类型定义之前 → `FaceExpr was not declared` 连锁编译错(实测踩到,和 setBright 前那条注释同一个坑)。数据表(enum/struct/数组/变量)放全局区无妨。
- **音频**:`gameSay` 泛化出 `gamePlayAtom(path)`;`gameSayPrompt` 按配方选原子;`gameReSay` 重念复用 gameWordIdx(词模式重念同一个词)。
- **X 词坑**:X 的 word1="box"(X 音,非首字母)。加 `GWORD_OK[26]` 位掩码表(仅 X=0b110),GA_WORD 只从"真以该字母开头"的词里随机;**改 `tools/fetch_images.py` 的词表要同步这张表** —— 已有自动守卫:`python3 tests/run_all.py` 会拿固件的 GWORD_OK 对词表校验,失配即红(2026-07-19 补)。
- **能力探测**:`gameAssetProbe()` 探 `<pack>/A/30-word1.wav` → `gCanWord`;`gImgAvail` P1 恒 false(GP2/GP3 自动被 gPromptOk 挡掉,P1 只暴露 GP0/GP1/GP4)。gameStart 里 `!gPromptOk → 回退 GP0`(换卡/换包不崩)。
- **脚手架**:隐字母配方(GP1/GP4)久未按对时,在唯一那次自动重念的同时 `gameReveal=true` 亮出答案;下一题复位。**不增加播报次数**,不破坏 b407e45 的省电修复。
  - ⚠️ **2026-07-19 改**:上面这版"被动等 4s 就亮字母"被推翻——它恰好架空了每个隐字母档要练的技能(GP1 练听、GP4 练拼读首字母),"按得慢就得答案"奖励被动。**新规则**:被动等待**只重念音频、绝不亮字母**;字母只靠**按错**换——错第 1 次只给方向箭头(`←  ?`,不泄字母),累计 `GAME_REVEAL_MISSES`(=2)次才 `gameReveal=true` 亮字母。把提示绑在"努力"上。`gameWrongCount` 每题清零,日志加 `miss_n`。阈值是单个常量,上机后可调(2↔3)。
- **设置菜单**:`SET_ROWS 14→15`,「模式」后插「游戏出题」(index 5);**changeRow case 5-12 全部 +1 到 6-13**,新 case 5 = 循环可用配方。NVS 键 `"gprompt"`,恢复默认归 0。
- **埋点**:game 日志加 `"m"`(配方)`"th"`(皮)`"w"`(词号),ok/miss 都带。

**真机待验**(编译过≠跑过,下次拷卡上机确认):
1. 设置里「游戏出题」◀▶ 在 us-teach 包应能循环到「只听单词音」;在 us-kid(歌包,无词音)应只有 GP0/GP1。
2. GP4 出题念的词,按首字母判定正确(尤其 X 不会念到 box)。
3. GP1/GP4 久按不动 → 4s 后重念一次并亮字母,之后安静。
4. 恢复默认后出题配方回「看字母听音」。

---

## 7. P2 实现记录(2026-07-08)

图模式落地,GP2/GP3 打开。编译过 flash 53%。改动仍在 `cardputer_abc.ino`:

**关键事实(实测,与设计文档 §1.3 略有出入,以此为准)**:
- **音图完全分包,不重叠**:us-teach/gb-teach 只有词音(`<L>/30-word1.wav`),**无任何图**;us-kid 只有词图(`<L>/<style>/w<n>m00.jpg`),**无词音**(只有整段歌 10-full.wav)。所以 GP3 必然跨包(音 us-teach + 图 us-kid),这就是"图可跨包、音不跨包"的由来。
- us-kid 词图**满覆盖**:26 字母 × word1/2/3 × 画风 A/B 全有,含 X 的 w1(box)/w2(xylophone)/w3(x-ray)。
- 图路径 = `<pack>/<L>/<style>/w<n>m00.jpg`(注意 style 是**子目录**,us-kid 有 A/ B/ 两个;us-teach 的字母目录下直接是 wav 没有 style 子目录)。

**实现**:
- `gImgPack`(供图包 slug)+ `gameImg`(本题解析出的图路径)两个全局;`gamePackHasImg(pk,L)` 探测、`gameImgPath(L,n)` 解析(优先当前画风,缺则另一画风,再缺返回 "")。
- `gameAssetProbe()`:图能力=优先当前包自带词图(如直接在 us-kid 上玩),否则遍历 packDirs 借第一个有图的(实际=us-kid)。⚠️ **开机直入游戏时 packDirs 尚空**(setup 里 gameStart 前没 scanPacks),probe 里加了 `if (packDirs.empty()) scanPacks()` 补扫,否则 boot 进游戏时 GP2/GP3 会误判不可用。
- **音图同源**:`gamePrompt` 里图的词号 = `gameWordIdx`(词模式念的那个词),名模式(GP2)随机挑一个以该字母开头的词。取图只从 `GWORD_OK` 有效词里选 → **X 的图永远是 xylophone/x-ray,不会是 box**(和念音一致)。
- `gameDraw`:词图配方非庆祝时 `drawJpgFile` 铺全屏当题面(不 fillScreen);顶栏/底部提示用 `setTextColor(fg,bg)` 自带背景块压在图上仍可读;隐字母+有图时**不画大"?"**(图即题面);**庆祝时不铺图**(回配色底+黄字母+YAY,让"答对"视觉上区分开)。

**真机待验(P2 增量)**:
1. us-teach 包 + 「单词音+配图」(GP3):屏出 us-kid 的单词插画、念 us-teach 的词、按首字母判定;答对切成绿底黄字母庆祝。
2. 「字母音+配图」(GP2):字母 + 图 + 念字母名同现(小屏字母压图中心,可接受?肉眼确认可读性)。
3. X 在 GP3:图是 xylophone/x-ray 不是 box。
4. **开机时若上次停在游戏 + GP2/GP3**:图能正常出(packDirs 补扫生效),不会因 packDirs 空而退回 GP0。
5. 直接在 us-kid(默认包)上玩:只有 GP0/GP1/GP2 可选(无词音→GP3/GP4 挡掉);注意 us-kid 无 10-name.wav,GP0/GP1/GP2 的字母名音会退成叮(这是 us-kid 非教学包的固有限制,游戏最佳仍是 us-teach)。
