#!/usr/bin/env python3
"""一键跑全部检查。

    python3 tests/run_all.py                    # 快检(源码不变量 + 发版包契约),< 1s
    python3 tests/run_all.py --compile          # 加编译冒烟(约 30-60s,需 arduino-cli)
    python3 tests/run_all.py --sd /Volumes/XXX/packs   # 顺带查真实 SD 卡
    python3 tests/run_all.py --all              # 全都要

退出码非 0 = 有检查未通过。
"""
import argparse
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
GREEN, RED, GREY, RESET = "\033[32m", "\033[31m", "\033[90m", "\033[0m"

# 与 README.md 的编译命令保持一致(改了这里也要改 README)
FQBN = ("m5stack:esp32:m5stack_cardputer:"
        "PSRAM=disabled,PartitionScheme=huge_app,USBMode=default,UploadMode=cdc")


def run(cmd, **kw):
    return subprocess.run(cmd, cwd=ROOT, **kw).returncode


def compile_smoke():
    """编译冒烟:抓 Arduino 自动原型陷阱、分区溢出、语法错。上机前的最后一道闸。"""
    print(f"\n{GREY}── 编译冒烟 ──────────────────────────────────────────────{RESET}")
    if subprocess.run(["which", "arduino-cli"], capture_output=True).returncode:
        print(f"  {RED}✗{RESET} 没装 arduino-cli(brew install arduino-cli),跳不过就装一个")
        return 1
    p = subprocess.run(
        ["arduino-cli", "compile", "--fqbn", FQBN, "firmware/cardputer_abc"],
        cwd=ROOT, capture_output=True, text=True)
    if p.returncode:
        print(f"  {RED}✗{RESET} 编译失败")
        for line in (p.stderr or p.stdout).splitlines():
            if "error:" in line or "Error" in line:
                print(f"      {RED}{line.strip()[:140]}{RESET}")
        return 1
    for line in p.stdout.splitlines():
        if "Sketch uses" in line or "Global variables" in line:
            print(f"  {GREEN}✓{RESET} {line.strip()}")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--compile", action="store_true", help="加编译冒烟(慢)")
    ap.add_argument("--sd", metavar="PATH", help="额外校验真实 SD 卡的 packs 目录")
    ap.add_argument("--all", action="store_true", help="等于 --compile")
    a = ap.parse_args()

    rc = 0
    rc |= run([sys.executable, str(HERE / "check_firmware.py")])
    rc |= run([sys.executable, str(HERE / "check_packs.py")])
    if a.sd:
        rc |= run([sys.executable, str(HERE / "check_packs.py"), a.sd])
    if a.compile or a.all:
        rc |= compile_smoke()

    print()
    if rc:
        print(f"{RED}✗ 有检查未通过{RESET}")
    else:
        print(f"{GREEN}✓ 全部通过{RESET}")
    return rc


if __name__ == "__main__":
    sys.exit(main())
