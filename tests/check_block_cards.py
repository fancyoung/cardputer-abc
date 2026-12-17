#!/usr/bin/env python3
"""独立验收四款设备的方块字母歌 ZIP，不解压，不依赖渲染工具。

    python3 tests/check_block_cards.py [--source /path/to/packs/us-kid]
"""
import argparse
import hashlib
import io
import re
import string
import struct
import wave
import zipfile
from pathlib import Path

from harness import Suite

ROOT = Path(__file__).resolve().parent.parent
PREFIX = "packs/block-abc/"
SIZES = {"adv": (240, 135), "zero": (320, 170), "faces": (320, 240), "tab5": (1280, 720)}
FRAMES = [f"w{w}{suffix}.jpg" for w in (1, 2, 3)
          for suffix in ("m00", "e00", "e01", "e02", "e03", "e04")]


def jpeg_size(data):
    """按段读取 SOF0，防止把 EXIF 缩略图或渐进式 JPEG 当成基线帧。"""
    if not data.startswith(b"\xff\xd8") or not data.endswith(b"\xff\xd9"):
        return None
    pos, size = 2, None
    while pos + 4 < len(data) and data[pos] == 0xff:
        marker, length = struct.unpack_from(">BH", data, pos + 1)
        if length < 2 or pos + 2 + length > len(data) - 2:
            return None
        if marker == 0xda:  # SOS，后面必须还有图像数据
            return size if pos + 2 + length < len(data) - 2 else None
        if 0xc0 <= marker < 0xd0 and marker != 0xc4:  # DHT 不是帧头
            if marker != 0xc0 or size or length < 11 or data[pos + 4] != 8:
                return None
            h, w = struct.unpack_from(">HH", data, pos + 5)
            size = w, h
        pos += 2 + length
    return None


def wav_frames(data):
    with wave.open(io.BytesIO(data), "rb") as wav:
        n = wav.getnframes()
        if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, 24000):
            raise ValueError("应为单声道 24 kHz PCM16")
        if not n or len(wav.readframes(n)) != n * 2:
            raise ValueError("WAV 为空或已截断")
        return n


def check_cues(data, samples, original=None):
    lines = data.decode("ascii").splitlines()
    if not 1 <= len(lines) <= 48:
        raise ValueError(f"时间点数量 {len(lines)} 超出 1–48")
    rows = []
    for line in lines:
        match = re.fullmatch(r"([0-9]+) +([123]) +1 +([0-4])", line)
        if not match:
            raise ValueError(f"无法引用对应的 effect 帧 {line!r}")
        t, word, frame = map(int, match.groups())
        if (not rows and t != 0) or (rows and t <= rows[-1][0]) or t * 24 >= samples:
            raise ValueError(f"时间必须从 0 严格递增且早于歌曲结尾，异常行 {line!r}")
        rows.append((t, word, frame))
    if rows[-1][1:] != (3, 0):
        raise ValueError("结尾应保留第 3 个词的第 0 帧")
    missing = {(w, f) for w in (1, 2, 3) for f in range(4)} - {(w, f) for _, w, f in rows}
    if missing:
        raise ValueError(f"时间轴未展示的 (词号, 帧号) {sorted(missing)}")
    if original is not None:
        # 原包的字母、合影、动作拍已换成新动画，只核对每次念词的时刻。
        source = [list(map(int, line.split())) for line in original.splitlines() if line.strip()]
        spoken = {(t, w) for t, w, variant, *_ in source if w in (1, 2, 3) and variant == 0}
        missing = spoken - {(t, w) for t, w, _ in rows}
        if not spoken or missing:
            raise ValueError(f"缺少原包念词时间点 (毫秒, 词号) {sorted(missing)}")


def check_pack(z, device, source):
    styles = "AB" if device == "faces" else "B"
    files = {"pack.txt", "ding.wav"}
    for letter in string.ascii_uppercase:
        files.update((f"{letter}/10-full.wav", f"{letter}/cues.txt"))
        files.update(f"{letter}/{style}/{f}" for style in styles for f in FRAMES)
    expected = {PREFIX + name for name in files}
    names = z.namelist()
    if len(names) != len(set(names)):
        raise ValueError("ZIP 有重名条目")
    actual = set(names)
    if expected != actual:
        raise ValueError(f"缺少 {sorted(expected - actual)[:3]}，多出 {sorted(actual - expected)[:3]}")

    lines = z.read(PREFIX + "pack.txt").decode().splitlines()
    settings = dict(line.strip().split("=", 1) for line in lines[1:] if "=" in line)
    if settings.get("intro_ms") != "0" or settings.get("finale") != "hold_last":
        raise ValueError("pack.txt 需设置 intro_ms=0 和 finale=hold_last")

    hashes = {}
    for letter in ["", *string.ascii_uppercase]:
        name = f"{letter}/10-full.wav" if letter else "ding.wav"
        data = z.read(PREFIX + name)
        try:
            samples = wav_frames(data)
            if source and data != (source / name).read_bytes():
                raise ValueError("音频与原包不同")
            hashes[name] = hashlib.sha256(data).digest()
            if not letter:
                continue
            name = f"{letter}/cues.txt"
            data = z.read(PREFIX + name)
            check_cues(data, samples, (source / name).read_bytes() if source else None)
            hashes[name] = hashlib.sha256(data).digest()
        except (ValueError, wave.Error, EOFError) as err:
            raise ValueError(f"{name} {err}") from err

    for letter in string.ascii_uppercase:
        for frame in FRAMES:
            name = f"{letter}/B/{frame}"
            data = z.read(PREFIX + name)
            size = jpeg_size(data)
            if size != SIZES[device]:
                raise ValueError(f"{name} 应为基线 JPEG {SIZES[device]}，读到 {size}")
            if device == "faces" and data != z.read(PREFIX + f"{letter}/A/{frame}"):
                raise ValueError(f"{name} 与 A 目录的镜像不一致")
    return hashes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="原包目录，直接包含 ding.wav 和 A–Z")
    args = parser.parse_args()
    s = Suite("方块字母歌 ZIP 验收")
    reference = None
    for device in SIZES:
        path = ROOT / f"block-abc-{device}.zip"
        try:
            with zipfile.ZipFile(path) as z:
                hashes = check_pack(z, device, args.source)
            if reference is None:
                reference = hashes
            changed = [f for f in hashes if hashes[f] != reference[f]]
            s.check(path.name, not changed, f"跨设备音频或时间轴不一致 {changed[:5]}")
        except (OSError, ValueError, zipfile.BadZipFile) as err:
            s.check(path.name, False, str(err))
    s.done()


if __name__ == "__main__":
    main()
