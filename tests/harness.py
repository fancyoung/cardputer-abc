#!/usr/bin/env python3
"""极简检查框架:不依赖 pytest(本项目是 demo 阶段,不堆测试全家桶)。

用法:
    from harness import Suite
    s = Suite("固件源码不变量")
    s.check("说明", 条件, "失败时的详情")
    s.done()        # 打印小结,失败则 exit(1)
"""
import sys

GREEN, RED, YELLOW, GREY, RESET = "\033[32m", "\033[31m", "\033[33m", "\033[90m", "\033[0m"


class Suite:
    def __init__(self, title):
        self.title = title
        self.passed = 0
        self.failures = []
        self.warnings = []
        print(f"\n{GREY}── {title} {'─' * max(0, 56 - len(title))}{RESET}")

    def check(self, name, cond, detail=""):
        """断言;cond 为假则记失败(不抛异常,跑完全部再汇总)"""
        if cond:
            self.passed += 1
            print(f"  {GREEN}✓{RESET} {name}")
        else:
            self.failures.append((name, detail))
            print(f"  {RED}✗{RESET} {name}")
            if detail:
                for line in str(detail).splitlines():
                    print(f"      {RED}{line}{RESET}")
        return bool(cond)

    def warn(self, name, cond, detail=""):
        """软检查:不通过只提醒,不影响退出码(用于"可能是有意为之"的情况)"""
        if cond:
            self.passed += 1
            print(f"  {GREEN}✓{RESET} {name}")
        else:
            self.warnings.append((name, detail))
            print(f"  {YELLOW}!{RESET} {name} {GREY}(警告){RESET}")
            if detail:
                for line in str(detail).splitlines():
                    print(f"      {YELLOW}{line}{RESET}")
        return bool(cond)

    def fatal(self, msg):
        """前置条件崩了(比如源文件都读不到)→ 直接失败退出,别让后续检查假通过"""
        print(f"  {RED}✗✗ 前置失败: {msg}{RESET}")
        self.failures.append(("前置条件", msg))
        self.summary()
        sys.exit(1)

    def summary(self):
        n_f, n_w = len(self.failures), len(self.warnings)
        bits = [f"{GREEN}{self.passed} 过{RESET}"]
        if n_f:
            bits.append(f"{RED}{n_f} 失败{RESET}")
        if n_w:
            bits.append(f"{YELLOW}{n_w} 警告{RESET}")
        print(f"  {GREY}└─{RESET} " + "  ".join(bits))
        return n_f

    def done(self):
        if self.summary():
            sys.exit(1)


def strip_comments(src):
    """去掉 // 行注释(尊重字符串/字符字面量),供解析 C++ 数组用。块注释本项目没用在这些表上。"""
    out = []
    for line in src.splitlines():
        buf, i, q = [], 0, None
        while i < len(line):
            c = line[i]
            if q:
                buf.append(c)
                if c == "\\":                       # 转义:整体吞掉下一个字符
                    if i + 1 < len(line):
                        buf.append(line[i + 1])
                    i += 2
                    continue
                if c == q:
                    q = None
            elif c in "\"'":
                q = c
                buf.append(c)
            elif c == "/" and i + 1 < len(line) and line[i + 1] == "/":
                break                               # 行注释:本行剩下的丢掉
            else:
                buf.append(c)
            i += 1
        out.append("".join(buf))
    return "\n".join(out)


def split_top_level(s):
    """按最外层逗号切分(忽略括号/方括号/大括号内和字符串内的逗号)。"""
    parts, buf, depth, q = [], [], 0, None
    i = 0
    while i < len(s):
        c = s[i]
        if q:
            buf.append(c)
            if c == "\\":
                if i + 1 < len(s):
                    buf.append(s[i + 1])
                i += 2
                continue
            if c == q:
                q = None
        elif c in "\"'":
            q = c
            buf.append(c)
        elif c in "([{":
            depth += 1
            buf.append(c)
        elif c in ")]}":
            depth -= 1
            buf.append(c)
        elif c == "," and depth == 0:
            parts.append("".join(buf).strip())
            buf = []
        else:
            buf.append(c)
        i += 1
    if "".join(buf).strip():
        parts.append("".join(buf).strip())
    return parts
