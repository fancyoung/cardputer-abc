#!/usr/bin/env python3
"""固件源码不变量检查(不编译、不上机,毫秒级)。

为什么是这些检查:这个项目是单文件 Arduino sketch,传统单元测试成本高收益低。
真正咬过人的是**跨文件/跨表的隐式耦合**——改了 A 忘了同步 B,编译照过、上机才炸。
每条检查都对应一个真实踩过或差点踩到的坑,注释里写明。

用法: python3 tests/check_firmware.py
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from harness import Suite, strip_comments, split_top_level, GREY, RESET

ROOT = Path(__file__).resolve().parent.parent
INO = ROOT / "firmware" / "cardputer_abc" / "cardputer_abc.ino"

sys.path.insert(0, str(ROOT / "tools"))


def arr_values(src, decl):
    """抽 `... decl[N] = { ... };` 里的元素(已去注释)"""
    m = re.search(re.escape(decl) + r"\s*\[[^\]]*\]\s*=\s*\{(.*?)\};", src, re.S)
    return split_top_level(m.group(1)) if m else None


def main():
    s = Suite("固件源码不变量")
    if not INO.exists():
        s.fatal(f"找不到固件源码 {INO}")
    raw = INO.read_text(encoding="utf-8")
    src = strip_comments(raw)

    # ---- 1. GWORD_OK ↔ 词表同步 -------------------------------------------
    # 坑:GWORD_OK 是"该字母的 word1/2/3 是否真以该字母开头"的位掩码,给"听词找首字母"
    # 用(X 的 word1="box" 不以 X 开头,必须排除)。它和 tools/fetch_images.py 的 WORDS
    # 是两处独立事实,改词表忘了改表 → 娃听到 box 却要按 X。编译发现不了。
    # 词表来自内容生产管线(tools/fetch_images.py)。纯固件仓没有它 → 跳过这一条,其余照查。
    try:
        from fetch_images import WORDS
    except Exception:
        WORDS = None

    gw = arr_values(src, "GWORD_OK")
    if not s.check("能解析出 GWORD_OK 表", gw is not None,
                   "源码里找不到 `static const uint8_t GWORD_OK[26] = {...};`(改名了?同步改本检查)"):
        s.done()
    s.check("GWORD_OK 有 26 项", len(gw) == 26, f"实际 {len(gw)} 项")

    if WORDS is None:
        print(f"  {'-'} GWORD_OK ↔ 词表一致性 {GREY}(跳过:本仓无 tools/fetch_images.py){RESET}")
    else:
        mismatch = []
        for i, L in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZ"):
            if i >= len(gw):
                break
            want = 0
            for n, (w, _) in enumerate(WORDS[L][:3]):
                if w.upper().startswith(L):
                    want |= 1 << n
            got = int(gw[i], 0)
            if got != want:
                words = [w for w, _ in WORDS[L][:3]]
                mismatch.append(f"{L}: 固件={got:#05b} 词表应为={want:#05b}  词={words}")
        s.check("GWORD_OK 与 tools/fetch_images.py 的 WORDS 一致", not mismatch,
                "\n".join(mismatch) + "\n改了词表就要同步 GWORD_OK(位0=word1 位1=word2 位2=word3)" if mismatch else "")

    # 每个字母至少要有 1 个可用词,否则"听词找首字母"该字母无题可出
    empty = [L for i, L in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZ")
             if i < len(gw) and int(gw[i], 0) == 0]
    s.check("每个字母至少有 1 个'以该字母开头'的词", not empty,
            f"这些字母掩码为 0,词模式会无题可出: {empty}")

    # ---- 2. 设置菜单三处对齐 ------------------------------------------------
    # 坑:SET_ROWS / labels[] / values[] / changeRow 的 case 序号是四处强耦合的。
    # P1 加"游戏出题"行时,case 5..12 全要 +1;漏一个 → 菜单点"夜间模式"却改了可视化。
    m = re.search(r"static const int SET_ROWS\s*=\s*(\d+)", src)
    if not s.check("能解析 SET_ROWS", m is not None):
        s.done()
    set_rows = int(m.group(1))
    labels = arr_values(src, "String labels")
    values = arr_values(src, "String values")
    s.check(f"labels[] 元素数 == SET_ROWS ({set_rows})",
            labels is not None and len(labels) == set_rows,
            f"labels 实际 {len(labels) if labels else '解析失败'} 项")
    s.check(f"values[] 元素数 == SET_ROWS ({set_rows})",
            values is not None and len(values) == set_rows,
            f"values 实际 {len(values) if values else '解析失败'} 项")

    # changeRow 的 case 必须覆盖 0..SET_ROWS-2(最后一行=电量,只读无 case)
    mc = re.search(r"void changeRow\s*\([^)]*\)\s*\{(.*?)\n\}", src, re.S)
    if s.check("能解析 changeRow()", mc is not None):
        cases = {int(x) for x in re.findall(r"case\s+(\d+)\s*:", mc.group(1))}
        need = set(range(set_rows - 1))          # 末行只读
        s.check(f"changeRow 覆盖全部可交互行 0..{set_rows - 2}", need <= cases,
                f"缺 case: {sorted(need - cases)}(加/删菜单行后 case 序号要跟着平移)")
        s.check("changeRow 没有越界 case", not (cases - need),
                f"多余 case: {sorted(cases - need)}(指向不存在的行,或末行电量不该有 case)")

    # ---- 3. Arduino 自动原型陷阱 -------------------------------------------
    # 坑(P1 实际踩到):Arduino 把自动生成的函数原型插到"第一个函数定义"之前。若在
    # 类型定义(enum FaceExpr 等)之前就出现函数定义,原型会引用尚未定义的类型 →
    # "FaceExpr was not declared" 连锁报错,且错误行号指向无辜的下游函数,极难定位。
    lines = src.splitlines()
    face_ln = next((i for i, l in enumerate(lines) if re.match(r"\s*enum FaceExpr\b", l)), None)
    if s.check("能定位 enum FaceExpr 定义", face_ln is not None):
        fn_re = re.compile(
            r"^(?:static\s+)?(?:void|bool|int|char|float|double|size_t|String|uint\d+_t|int\d+_t)\s+"
            r"[A-Za-z_]\w*\s*\([^;]*\)\s*\{")
        early = [(i + 1, lines[i].strip()[:60]) for i in range(face_ln) if fn_re.match(lines[i])]
        s.check("类型定义(enum FaceExpr)之前没有函数定义", not early,
                "以下函数定义出现得太早,会把 Arduino 自动原型顶到类型定义之前:\n"
                + "\n".join(f"  L{ln}: {t}" for ln, t in early)
                + "\n把函数定义挪到 FaceExpr 之后(数据表/变量声明留在前面无妨)")

    # ---- 4. 游戏表结构 ------------------------------------------------------
    kc = arr_values(src, "GAME_KEYCOL")
    s.check("GAME_KEYCOL 有 26 项", kc is not None and len(kc) == 26,
            f"实际 {len(kc) if kc else '解析失败'} 项(方向提示按它算目标在左/右)")
    if kc and len(kc) == 26:
        bad = [(chr(65 + i), v) for i, v in enumerate(kc) if not (0 <= int(v, 0) <= 9)]
        s.check("GAME_KEYCOL 值都在 0..9 列范围", not bad, f"越界: {bad}")

    mg = re.search(r"GPROMPTS\[\]\s*=\s*\{(.*?)\n\};", src, re.S)
    if s.check("能解析 GPROMPTS 配方表", mg is not None):
        rows = [r for r in split_top_level(mg.group(1)) if r.strip().startswith("{")]
        s.check("GPROMPTS 至少有 1 个配方", len(rows) >= 1)
        badrow = [r[:50] for r in rows if len(split_top_level(r.strip().strip("{}"))) != 5]
        s.check("GPROMPTS 每行 5 个字段(showLetter/showImg/aud/en/zh)", not badrow,
                "字段数不对的行:\n" + "\n".join(badrow) if badrow else "")
        # 配方表变长了但 NVS 校验没跟上 → 旧存档可能指向不存在的配方
        s.check("配方数由 sizeof 推导(GP_COUNT 不写死)",
                re.search(r"GP_COUNT\s*=\s*sizeof\(GPROMPTS\)", src) is not None,
                "GP_COUNT 应为 sizeof(GPROMPTS)/sizeof(GPROMPTS[0]),写死数字会和表脱节")

    # ---- 5. NVS 键完整性 ----------------------------------------------------
    # 坑:新加设置项要三件套齐全——读(getUChar)、写(putUChar)、恢复默认。
    # 漏"恢复默认"→ 转手送人时残留上一个娃的配置;漏"读"→ 重启丢设置。
    for key in ["gprompt", "gtheme", "playmode"]:
        has_read = re.search(rf'get\w+\("{key}"', src) is not None
        has_write = re.search(rf'put\w+\("{key}"', src) is not None
        s.check(f'NVS "{key}" 有读也有写', has_read and has_write,
                f"读={has_read} 写={has_write}")
    # 恢复默认块里应把游戏相关键都写回
    mr = re.search(r"case\s+\d+\s*:\s*\n(.*?)break;", src, re.S)
    reset_blk = mr.group(1) if mr else ""
    for key in ["gprompt", "gtheme", "playmode"]:
        s.warn(f'"恢复默认"里重置了 "{key}"', f'"{key}"' in reset_blk,
               "转手/送人前的恢复默认应清掉它(不清=残留上个用户的设置)")

    # ---- 6. 歌词卡与普通教学包共用播放状态 ----------------------------------
    # 少一个开关、切回老包、数字键都不能误入歌词卡。逐个模式的 cycleHold 会重画字母，
    # 要在它之前接管末帧，且不可跳过夜间和超时熄屏。
    loader = src.partition("void loadPackFps()")[2].partition("\n}")[0]
    s.check("每次读包都以两个配置共同启用歌词卡",
            all(t in loader for t in ('"intro_ms=0"', '"finale=hold_last"',
                                      "bool noIntro = false", "holdLast = false",
                                      "songCardPack = noIntro && holdLast")))
    display = src.partition("void updateDisplay()")[2].partition("\n}")[0]
    s.check("歌词卡尊重夜间和熄屏，优先于写字开场、逐个候命与合影",
            0 <= display.find("if (nightMode)") < display.find("drawSongCard(")
            < display.find("playMs < INTRO_MS") < display.find("if (cycleHold)")
            and "SCROFF_PLAY_MS : screenOffMs" in display
            and "songCardPack && curLetter >= 'A' && curLetter <= 'Z'" in src)
    card = src.partition("void drawSongCard(")[2].partition("\n}")[0]
    s.check("歌词卡按 cue 踩拍、播完取末帧、关动效显示静态图",
            all(t in card for t in ("CUE_LEAD", "ST_IDLE", "animFx", "drawImage(")))
    s.check("歌词卡在暂停和全屏提示后能恢复",
            "letterStart = millis() - pausedSongMs" in src
            and re.search(r"if \(volOverlayUntil\)\s*\{[^}]*curImg = -1", display) is not None)

    s.done()


if __name__ == "__main__":
    main()
