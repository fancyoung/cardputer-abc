#!/usr/bin/env python3
"""读 SD 上的使用日志(/cardputer-abc/log.jsonl)出家长统计。

用法:
    python3 tools/stats.py /Volumes/<SD>/cardputer-abc/log.jsonl
    python3 tools/stats.py log.jsonl              # 拷到本地后

设计见 docs/usage-logging-design.md。P0 阶段日志主要是 press 事件;游戏上线后会有
target/press(带 ok/rt)/reward,本脚本已为其留好聚合(有数据就出,没有就跳过)。
统计方式可持续优化——原则是"数据全,先收着"。
"""
import sys, json
from collections import Counter, defaultdict


def load(path):
    rows = []
    with open(path, encoding="utf-8") as f:
        for ln in f:
            ln = ln.strip()
            if not ln:
                continue
            try:
                rows.append(json.loads(ln))
            except json.JSONDecodeError:
                pass  # 容忍断电截断的最后一行
    return rows


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    rows = load(sys.argv[1])
    if not rows:
        sys.exit("日志为空")

    presses = [r for r in rows if r.get("ev") == "press"]
    boots = sorted({r.get("boot", 0) for r in rows})
    has_wall = any("wall" in r for r in rows)

    print(f"=== 总览 ===")
    print(f"事件 {len(rows)} 条 · 按键 {len(presses)} 次 · 开机 {len(boots)} 次 · 墙钟时间:{'有' if has_wall else '无(仅相对时间)'}")

    # 高频键 / 每键次数(按模式分)
    by_key = Counter(r.get("key", "?") for r in presses)
    print("\n=== 高频键(Top 15)===")
    for k, n in by_key.most_common(15):
        print(f"  {k!r:6} {n}")

    by_mode = Counter(r.get("mode", "?") for r in presses)
    print("\n=== 各模式按键占比 ===")
    for m, n in by_mode.most_common():
        print(f"  {m:8} {n}  ({n*100//max(len(presses),1)}%)")

    # 每次开机:按键数 + 时长(ms 跨度)+ 用过的模式
    print("\n=== 每次开机(会话)===")
    for b in boots:
        rs = [r for r in rows if r.get("boot") == b]
        ps = [r for r in rs if r.get("ev") == "press"]
        ms = [r.get("ms", 0) for r in rs]
        span = (max(ms) - min(ms)) / 1000 if ms else 0
        modes = sorted({r.get("mode") for r in ps if r.get("mode")})
        print(f"  boot {b}: {len(ps)} 键 · {span:.0f}s · 模式 {','.join(modes) or '-'}")

    # 游戏数据(有才出):每目标字母 准确率 / 平均反应时
    game = [r for r in presses if r.get("ev") == "press" and "tgt" in r and "ok" in r]
    if game:
        print("\n=== 游戏:每字母 准确率 / 平均反应时 ===")
        agg = defaultdict(lambda: {"n": 0, "ok": 0, "rt": []})
        for r in game:
            a = agg[r["tgt"]]
            a["n"] += 1; a["ok"] += int(r["ok"])
            if r.get("ok") and isinstance(r.get("rt"), (int, float)):
                a["rt"].append(r["rt"])
        for tgt in sorted(agg):
            a = agg[tgt]
            acc = a["ok"] * 100 // max(a["n"], 1)
            rt = sum(a["rt"]) / len(a["rt"]) if a["rt"] else 0
            print(f"  {tgt}: 准确率 {acc}% ({a['ok']}/{a['n']}) · 平均反应 {rt:.0f}ms")
    else:
        print("\n(暂无游戏数据 —— 游戏模式上线后这里出每字母准确率/反应时)")


if __name__ == "__main__":
    main()
