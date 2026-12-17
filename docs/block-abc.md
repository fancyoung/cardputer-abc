# 方块儿歌

每首歌对应一个字母和三个词。画面中间是单个 3D 模型，左上角显示大小写字母，底部的英文单词标黄目标字母，旁边标中文。唱到 `box` 时标末尾的 x。E 歌里 `engine` 跟着警笛声出现，沿用原词表的消防车语境。

## 直接看

- 在本机浏览器打开仓库根目录的 `block-abc-player.html`。按 A–Z 播放，空格暂停或继续。点单词跳到动作前一秒，右上角切换屏幕。结束后一直显示最后一个词，直到换歌或重播。
- `block-abc-sample.mp4` 是 A 的完整示例。`block-abc-mp4.zip` 有 26 个 1280×720 视频，每首多保留 2 秒画面。视频播放器在文件结束后的行为由播放器控制。
- `block-abc-all.jpg` 按 A–Z 排列 78 张静态词图，每行两个字母。预览页为离线使用，另压缩了音频和 Tab5 预览图。设备包保留原 WAV。
- 所有导出文件均为本地生成物，未随源码发布。

## 设备包

每个 ZIP 都含相同的 `packs/block-abc/` 路径。每张卡选对应尺寸的一份，放在该设备已有内容包旁，在设置里选择「方块儿歌」。不要混合解压不同尺寸。包里保留提示音，不包含 `active.txt`，合并时可保留原来的默认包。要玩听词游戏，继续保留原来的教学包与游戏音效。

| 文件 | 横屏像素 | 已实现的范围 |
| --- | --- | --- |
| `block-abc-adv.zip` | 240×135 | 配合当前仓固件。唱完保留第三词，直到换歌、切换功能或按设置熄屏。旧固件仍会进写字开场和合影。 |
| `block-abc-faces.zip` | 320×240 | 按同族固件的原生尺寸导出，A、B 两个画风目录内容相同。现有 Faces 完整模式保留约 8 秒，逐个模式会回到字母。 |
| `block-abc-zero.zip` | [320×170](https://docs.m5stack.com/en/CardputerZero) | 按屏幕尺寸导出。播放端需支持下面的时间轴，仓内没有 Zero 播放器。 |
| `block-abc-tab5.zip` | [1280×720](https://docs.m5stack.com/en/core/Tab5) | 原生横屏图。播放端需支持下面的时间轴，仓内没有 Tab5 播放器。 |

四款已验证帧尺寸、时间轴、音频和裁切，尚未上机。ADV 的合并固件位于 `firmware/cardputer_abc/block-abc-adv_merged.bin`，仅适用于 ADV。此任务没有写入设备或 SD 卡。

## 构图和动作

- 原创方块几何、像素材质与背景。3D 渲染器从正面、右侧和上方取景，使用深度缓冲、阴影贴图和环境光遮蔽。每个词四个姿势共用机位和比例。背景另画，母图为 1360×720，裁切到最窄的 4:3 仍保留完整主体、英文与中文。
- 歌曲及原始念词节拍来自本地 `us-kid` 包的 `10-full.wav` 和 `cues.txt`，配合原词表与 `suno/full-pieces.md`。素材未使用游戏原版角色模型或贴图。调研库《研究资料归档》的 `_raw/mc-ai-building-radar/00-MC-小白入门.md` 介绍了按坐标搭建方块的方法。
- 每字母的 `cues.txt` 每行是「毫秒 词号 1 姿势号」。读到时间 t 时，取时间戳不晚于 t + 150 ms 的最后一条。念词沿用原包的提前显示，动作已补偿提前量。最多 48 条。末条为第 3 词的完整姿势，播放器结束时不要清屏。
- 例子为 `A/B/w1e02.jpg`，表示 A 歌 B 画风的第一个词 apple 被咬了两口。00 是完整姿势，01–03 对应动作，04 强调字母。关动效或缺帧时 ADV 使用 `w1m00.jpg`。配置同时包含 `intro_ms=0` 和 `finale=hold_last` 才会进入当前 ADV 的歌词卡模式。

## 重建

在仓库根目录运行。渲染用现有 Python 3.10、Pillow 12.2、C++17 编译器和 macOS 的 Arial Rounded Bold、STHeiti Medium。音视频预览另用 FFmpeg。可以修改 `tools/block_cards.py` 中的字体路径。原包目录应包含 `ding.wav` 和 A–Z 子目录。

```sh
SOURCE=../ai-script/projects/cardputer-abc/build/sd-ready/packs/us-kid
PYTHON="$HOME/conda/envs/ai_env/bin/python"
"$PYTHON" -B tools/block_pack.py "$SOURCE"
python3 -B tests/check_block_cards.py --source "$SOURCE"
"$PYTHON" -B tools/block_preview.py --gallery --movies "$SOURCE"
python3 -B tests/run_all.py --compile
```

重新导出会覆盖同名生成物。词表与版式在 `tools/block_cards.py`，动作模型在 `tools/block_animals.py`、`block_food.py`、`block_nature.py`、`block_objects.py`，时间轴在 `tools/block_pack.py`。只运行 `tools/block_preview.py` 会从已生成的设备包重做两张总览图。
