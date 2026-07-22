# tests — 检查脚本

```bash
python3 tests/run_all.py                          # 快检,< 0.2s,改完代码随手跑
python3 tests/run_all.py --compile                # 加编译冒烟(~13s),上机前跑
python3 tests/run_all.py --sd /Volumes/XXX/packs  # 拷卡后验卡
```

退出码非 0 = 有检查没过。零依赖(纯 Python 标准库,不需要 pytest/ffprobe)。

## 为什么不是"单元测试"

这是单文件 Arduino sketch + 一堆 SD 资产。把 2200 行 `.ino` 拆出来做 host 端单元测试,
成本高、收益低——因为**真正咬过人的 bug 都不在 C++ 逻辑里**:

| 真实事故 | 单元测试能抓吗 | 这里怎么抓 |
|---|---|---|
| X 的 word1="box" 不以 X 开头,"听词找首字母"出错题 | ✗ 数据契约,不是逻辑 | `check_firmware` 拿固件的 GWORD_OK 对 `fetch_images.WORDS` |
| 菜单加一行,`changeRow` 的 case 忘了平移 → 点 A 改了 B | ✗ 编译照过 | `check_firmware` 对齐 SET_ROWS/labels/values/case |
| 函数定义放在类型定义前 → Arduino 原型陷阱,报错指向无辜函数 | ✗ 是源码布局 | `check_firmware` 检查 enum FaceExpr 之前无函数定义 |
| 包里缺 `ding.wav` → "每键必响"静默破功(2026-07-05) | ✗ 是资产 | `check_packs` 逐包查 |
| 词音/词图缺 → 游戏某档静默降级 | ✗ 是资产 | `check_packs` 查 26 字母覆盖 |
| `._*.wav` AppleDouble 混进包 → 播出噪音 | ✗ 是资产 | `check_packs` 扫垃圾文件 |

所以这里做的是**契约检查**:守住"源码 ↔ 词表 ↔ SD 资产"三者之间的隐式耦合。
这些耦合改一处忘一处时,编译器和真机都不会当场报错,只会在娃玩到某个字母时才暴露。

## check_firmware.py — 固件源码不变量

不编译、不上机,直接解析 `.ino` 文本。

- **GWORD_OK ↔ 词表同步**:改了 `tools/fetch_images.py` 的 WORDS 必须同步固件位掩码
- **设置菜单四处对齐**:`SET_ROWS` / `labels[]` / `values[]` / `changeRow` 的 case 覆盖
- **Arduino 原型陷阱**:`enum FaceExpr` 之前不许有函数定义(数据表/变量无妨)
- **游戏表结构**:GAME_KEYCOL 26 项值域、GPROMPTS 字段数、GP_COUNT 由 sizeof 推导
- **NVS 键三件套**:每个设置键要有读、有写、恢复默认里有重置

## check_packs.py — SD 内容包契约

纯 Python 解 WAV 头(不调 ffprobe,323 个文件 0.1s)。

- `active.txt` 指向存在的包;每包有 `ding.wav`、26 字母目录
- 教学包五件套(`10-name`/`20-phonics`/`30-word1..3`)26 字母齐全 — 游戏出题音的来源
- 词图 `<字母>/<画风>/w1m00.jpg` 覆盖 26 字母 × 该包提供的每种画风
  (只有单画风是合法的,固件会退到另一画风;但**部分字母缺**会被抓出来)
- 游戏跨包依赖:至少一个包供词音、至少一个包供词图(音不跨包、图可跨包)
- `_game/` 音效池、文件卫生(`._*` / `.DS_Store` / 扩展名白名单)、WAV 格式统一

传路径即可校验真实 SD 卡:`python3 tests/check_packs.py /Volumes/XXX/packs`

## 加新检查

`harness.py` 提供 `Suite.check/warn/fatal` 和两个 C++ 解析工具
(`strip_comments` / `split_top_level`,按最外层逗号切分、忽略字符串和嵌套括号)。

**新检查务必做反向验证**——故意把源码/资产改坏,确认它真的会红。
一条从没红过的检查等于没写。本目录所有检查都这么验过(注入 GWORD_OK 失配、菜单
行数错位、case 缺失、函数提前定义、删 ding.wav、删词音、混入 `._*`、44.1kHz 立体声、
active.txt 指向空包、部分字母缺画风 —— 逐条确认会红)。
