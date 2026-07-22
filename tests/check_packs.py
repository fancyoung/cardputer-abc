#!/usr/bin/env python3
"""SD 内容包契约检查(纯 Python 解 WAV 头,不调 ffprobe,秒级)。

检查的是**固件写死依赖、但资产侧容易悄悄破坏**的约定。每条对应真实风险:
缺 ding.wav → "每键必响"静默破功(2026-07-05 踩过);词音缺 → 游戏"听词"档无声;
词图缺 → 跨包配图档出不来;AppleDouble `._*.wav` → 被当音频段播出噪音。

用法:
    python3 tests/check_packs.py                      # 查发版目录 build/sd-ready/packs
    python3 tests/check_packs.py /Volumes/XXX/packs   # 查真实 SD 卡(拷卡后确认)
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from harness import Suite, GREY, RESET

ROOT = Path(__file__).resolve().parent.parent
LETTERS = [chr(c) for c in range(65, 91)]

# 固件/发包约定(docs/sd-package.md)
WANT_RATE, WANT_BITS, WANT_CH = 24000, 16, 1
ALLOWED_EXT = {".wav", ".txt", ".jpg"}
TEACH_ATOMS = ["10-name.wav", "20-phonics.wav", "30-word1.wav", "40-word2.wav", "50-word3.wav"]


def wav_fmt(p):
    """读 WAV 头 → (声道, 采样率, 位深, 是否PCM);失败返回 None。不依赖 ffprobe。"""
    try:
        with open(p, "rb") as f:
            if f.read(4) != b"RIFF":
                return None
            f.read(4)
            if f.read(4) != b"WAVE":
                return None
            while True:
                hdr = f.read(8)
                if len(hdr) < 8:
                    return None
                cid, sz = struct.unpack("<4sI", hdr)
                if cid == b"fmt ":
                    d = f.read(sz)
                    fmt, ch, rate, _br, _ba, bits = struct.unpack("<HHIIHH", d[:16])
                    return ch, rate, bits, fmt == 1
                f.seek(sz + (sz & 1), 1)
    except Exception:
        return None


def main():
    explicit = len(sys.argv) > 1
    base = Path(sys.argv[1]) if explicit else ROOT / "build" / "sd-ready" / "packs"
    if not explicit and not base.is_dir():
        # 纯固件仓没有 build/(内容包单独从 Releases 下载)→ 跳过而不是失败
        print(f"\n{GREY}── SD 内容包契约 (跳过:本仓无 {base});要查卡请传路径:"
              f" python3 tests/check_packs.py /Volumes/XXX/packs{RESET}")
        return 0
    s = Suite(f"SD 内容包契约  [{base}]")
    if not base.is_dir():
        s.fatal(f"目录不存在: {base}\n(发版目录默认 build/sd-ready/packs;查 SD 卡请传路径)")

    packs = sorted(d.name for d in base.iterdir()
                   if d.is_dir() and not d.name.startswith((".", "_")))
    s.check("至少有 1 个内容包", packs, f"{base} 下没有包目录")
    print(f"      包: {', '.join(packs)}")

    # ---- active.txt 指向存在的包(固件启动读它选默认包) ----
    act = base / "active.txt"
    if s.check("有 active.txt", act.exists(), "固件靠它选默认包;缺了会退回扫到的第一个目录"):
        name = act.read_text(encoding="utf-8").strip()
        s.check(f'active.txt 指向存在的包 ("{name}")', name in packs,
                f"指向 {name!r},但现有包只有 {packs}")

    # ---- 逐包结构 ----
    img_capable = []            # 能供词图的包(游戏配图档跨包借它)
    word_capable = []           # 有词音的包(游戏"听词"档需要)
    for pk in packs:
        d = base / pk
        # 每包必须有 ding.wav:非字母键的反馈音。2026-07-05 真踩过——缺它 playDing() 静默失败,
        # "每按必有反馈"的产品前提直接破功,而且没有任何报错。
        s.check(f"[{pk}] 有 ding.wav", (d / "ding.wav").exists(),
                "缺它 = 非字母键无反馈音,且静默无报错")

        missing_letters = [L for L in LETTERS if not (d / L).is_dir()]
        s.check(f"[{pk}] 26 个字母目录齐全", not missing_letters, f"缺: {missing_letters}")

        # 有 30-word1 视为教学包 → 五件套必须每字母齐全(游戏出题音的来源)
        if (d / "A" / "30-word1.wav").exists():
            word_capable.append(pk)
            gaps = [f"{L}/{a}" for L in LETTERS for a in TEACH_ATOMS
                    if (d / L).is_dir() and not (d / L / a).exists()]
            s.check(f"[{pk}] 教学原子五件套 26 字母齐全", not gaps,
                    f"缺 {len(gaps)} 个: {gaps[:6]}{' ...' if len(gaps) > 6 else ''}")

        # 词图:<字母>/<画风>/w<n>m00.jpg。游戏配图档要求 26 字母 × 该包提供的每种画风都有 w1。
        # 画风集合取全字母并集(不能只看字母 A:若恰好 A 缺某画风,会漏检其余 25 个字母)。
        # 只提供单画风是合法的(固件 gameImgPath 会退到另一画风),但"部分字母缺"必须抓出来。
        styles = sorted({st for L in LETTERS for st in ("A", "B") if (d / L / st).is_dir()})
        if styles:
            img_capable.append(pk)
            gaps = [f"{L}/{st}" for L in LETTERS for st in styles
                    if not (d / L / st / "w1m00.jpg").exists()]
            s.check(f"[{pk}] 词图 w1m00 覆盖 26 字母 × 画风{styles}", not gaps,
                    f"缺 {len(gaps)} 处: {gaps[:6]}{' ...' if len(gaps) > 6 else ''}")

    # ---- 游戏模式的跨包依赖(docs/game-modes-v2-design.md)----
    # 音不跨包、图可跨包:所以"听词"档要求某个包自带词音,"配图"档只要全局有一个供图包即可。
    s.check("至少一个包能供词音(游戏'听单词'档依赖)", word_capable,
            "没有任何包有 30-word1.wav → 词模式配方会被全部禁用")
    s.check("至少一个包能供词图(游戏'配图'档依赖)", img_capable,
            "没有任何包有 <字母>/<画风>/w1m00.jpg → 配图配方会被全部禁用")
    print(f"      供词音: {word_capable or '无'}   供词图: {img_capable or '无'}")

    # ---- 游戏音效池 ----
    g = base / "_game"
    if s.check("有 _game 音效池目录", g.is_dir(), "缺了游戏会退回代码合成音(能跑,但没那么好听)"):
        s.check("_game 有 congrats-*.wav", list(g.glob("congrats-*.wav")), "答对的祝贺音池")
        s.check("_game 有 wrong-*.wav", list(g.glob("wrong-*.wav")), "答错的温柔提示音池")

    # ---- 全局文件卫生 ----
    # `._*` 是 macOS AppleDouble:文件名以 .wav 结尾会被"目录下 wav 按名排序连播"的逻辑吃进去,
    # 播出一段噪音。固件虽已加过滤,资产侧也不该带。
    appledouble = [str(p.relative_to(base)) for p in base.rglob("._*")]
    s.check("没有 macOS AppleDouble (._*) 文件", not appledouble,
            f"{len(appledouble)} 个: {appledouble[:5]}\n清理: find <dir> -name '._*' -delete")
    dsstore = [str(p.relative_to(base)) for p in base.rglob(".DS_Store")]
    s.warn("没有 .DS_Store", not dsstore,
           f"{len(dsstore)} 个: {dsstore[:5]}\n发包脚本用 -x '.*' 会滤掉,但按 docs/sd-package.md 应清理")

    bad_ext = [str(p.relative_to(base)) for p in base.rglob("*")
               if p.is_file() and not p.name.startswith(".") and p.suffix.lower() not in ALLOWED_EXT]
    s.check(f"只含约定的扩展名 {sorted(ALLOWED_EXT)}", not bad_ext,
            f"意外文件: {bad_ext[:8]}")

    # ---- 音频格式(固件按固定采样率喂 I2S,不做重采样)----
    wrong = []
    n_wav = 0
    for p in base.rglob("*.wav"):
        if p.name.startswith("."):
            continue
        n_wav += 1
        info = wav_fmt(p)
        if info is None:
            wrong.append(f"{p.relative_to(base)}: WAV 头解析失败(损坏?)")
            continue
        ch, rate, bits, pcm = info
        if not (ch == WANT_CH and rate == WANT_RATE and bits == WANT_BITS and pcm):
            wrong.append(f"{p.relative_to(base)}: {ch}ch {rate}Hz {bits}bit pcm={pcm}")
    s.check(f"全部 {n_wav} 个 WAV 都是 {WANT_BITS}bit PCM mono {WANT_RATE}Hz", not wrong,
            f"{len(wrong)} 个不符:\n" + "\n".join(wrong[:8])
            + ("\n..." if len(wrong) > 8 else "") if wrong else "")

    s.done()


if __name__ == "__main__":
    main()
