#!/usr/bin/env python3
"""Generate small LVGL font subsets for the approved 320x240 UI.

Requirements:
- Node.js + local lv_font_conv checkout (LV_FONT_CONV_JS can override the path)
- HarmonyOS Sans SC Medium/Bold sources (FONT_DIR can override the path)

The common 15 px font contains GB2312 level-1 Chinese so arbitrary common
Chinese search queries and inventory strings can be displayed. Every smaller
UI font includes all non-ASCII characters found in main/app_ui.c; missing glyphs
fall back to the common font.
"""
from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys

PROJECT = Path(__file__).resolve().parents[1]
APP_UI = PROJECT / "main" / "app_ui.c"
OUT = PROJECT / "main" / "ui_fonts"
FONT_DIR = Path(os.environ.get("FONT_DIR", "/Users/lian/Projects/xiaozhi-esp32/resources/fonts/d2"))
CONVERTER = Path(os.environ.get("LV_FONT_CONV_JS", "/Users/lian/Tools/udoudou_lv_font_conv/lv_font_conv.js"))
NODE = os.environ.get("NODE") or "/Users/lian/.dsh/dsh-runtimes/dsh-primary-runtime/dependencies/node/bin/node"

# name, source weight, size, fallback to the common font
FONTS = [
    ("ui_font_10", "Medium", 10, True),
    ("ui_font_12", "Medium", 12, True),
    ("ui_font_b12", "Bold", 12, True),
    ("ui_font_b14", "Bold", 14, True),
    ("ui_font_b18", "Bold", 18, True),
    ("ui_font_b20", "Bold", 20, True),
    ("ui_font_b24", "Bold", 24, True),
    ("ui_font_b30", "Bold", 30, True),
    ("ui_font_b42", "Bold", 42, True),
    ("ui_font_common15", "Medium", 15, False),
]


def gb2312_level1() -> str:
    chars: list[str] = []
    for hi in range(0xB0, 0xD8):
        for lo in range(0xA1, 0xFF):
            try:
                ch = bytes((hi, lo)).decode("gb2312")
            except UnicodeDecodeError:
                continue
            if "\u4e00" <= ch <= "\u9fff":
                chars.append(ch)
    return "".join(chars)


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    source = APP_UI.read_text(encoding="utf-8")
    ui_chars = "".join(sorted({ch for ch in source if ord(ch) > 0x7F}))
    print(f"UI non-ASCII glyphs: {len(ui_chars)}")
    common_chars = "".join(sorted(set(ui_chars + gb2312_level1() + "，。：？！、；“”‘’–—（）")))
    print(f"Common query glyph candidates: {len(common_chars)}")

    for name, weight, size, use_fallback in FONTS:
        src = FONT_DIR / f"HarmonyOS_Sans_SC_{weight}.ttf"
        if not src.exists():
            raise SystemExit(f"missing font source: {src}")
        symbols = common_chars if name == "ui_font_common15" else ui_chars
        output = OUT / f"{name}.c"
        cmd = [
            NODE, str(CONVERTER),
            "--font", str(src),
            "--symbols", symbols,
            "-r", "0x20-0x7E",
            "--size", str(size),
            "--bpp", "4",
            "--format", "lvgl",
            "--lv-font-name", name,
            "--no-kerning",
            "-o", str(output),
        ]
        if use_fallback:
            cmd += ["--lv-fallback", "ui_font_common15"]
        print("generate", name, "size", size, weight)
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
        text = output.read_text(encoding="utf-8")
        if use_fallback:
            marker = "/*Initialize a public general font descriptor*/"
            if marker not in text:
                raise SystemExit(f"marker missing in {output}")
            text = text.replace(
                marker,
                "extern const lv_font_t ui_font_common15;\n\n" + marker,
                1,
            )
            output.write_text(text, encoding="utf-8")
        print(f"  -> {output.name}: {output.stat().st_size:,} bytes of C")

    header = OUT / "ui_fonts.h"
    with header.open("w", encoding="utf-8") as f:
        f.write("#pragma once\n\n#include \"lvgl.h\"\n\n")
        for name, _, _, _ in FONTS:
            f.write(f"extern const lv_font_t {name};\n")
    print("wrote", header)
    return 0


if __name__ == "__main__":
    sys.exit(main())
